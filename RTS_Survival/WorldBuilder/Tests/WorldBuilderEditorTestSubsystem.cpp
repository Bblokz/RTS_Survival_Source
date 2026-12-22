// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderEditorTestSubsystem.h"

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "Algo/ForEach.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Game/Net/Lobby/RTSCoopCustomMap.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopArrival.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderCameraPawn.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderController.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "RTS_Survival/WorldBuilder/UI/W_WorldBuilder.h"
#include "WorldBuilderTestChecks.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSWorldBuilderTest, Log, All);

namespace WorldBuilderEditorTestPrivate
{
	const TCHAR* const TestSwitch = TEXT("RTSWorldBuilderTest");
	const TCHAR* const ShotsArgument = TEXT("RTSWorldBuilderShots=");
	const TCHAR* const TestMapName = TEXT("WB automatic test");
	const TCHAR* const TestMissionName = TEXT("WB automatic mission");
	const TCHAR* const TestCoopName = TEXT("WBCoopTest");
	const TCHAR* const TestSkirmishName = TEXT("WBSkirmishTest");
	const FVector2D GuardPlace(3000.0, 16000.0);
	const FVector2D BuildingPlace(3000.0, -16000.0);
	const FVector2D GatherPlace(15000.0, 15000.0);
	const FVector2D VillagePlace(0.0, 20000.0);
	const FVector2D LandingPlace(0.0, -12000.0);
	const FVector2D BridgePlace(12000.0, -16000.0);
	const FVector2D CirclePlace(-24000.0, -22000.0);
	const FVector2D BoxPlace(-24000.0, -19500.0);
	const FVector2D ProtectedPlace(-27000.0, -9000.0);
	// Of a force that only comes at the highest difficulty.
	const FVector2D ReservePlace(10000.0, -8000.0);

	int32 CountStarts(const UWorldBuilderEditor& Editor) { return Editor.GetDocument()->Header.Starts.Num(); }

	/** @return Whether the ground is exactly the same on both sides, and every place still has its full weight of paint. */
	/** @return How many objects have no partner of their kind on one of the mirrored places. */
	int32 CountWithoutPartner(const UWorldBuilderEditor& Editor)
	{
		// An object this close to the line between two parts is its own partner.
		constexpr double ReachCm = 10.0;
		const TArray<FWorldBuilderObject>& Objects = Editor.GetDocument()->Objects;
		const auto GetMiddle = [&Editor](const FWorldBuilderObject& Object)
		{
			return Object.Position + (Editor.GetObjectMiddle(Object.CatalogId) * Object.Scale).GetRotated(Object.Yaw);
		};
		int32 Count = 0;
		for (const FWorldBuilderMirrorMap& Map : WorldBuilderMirror::GetMaps(Editor.GetMirrorOptions()))
		{
			for (const FWorldBuilderObject& Object : Objects)
			{
				const FVector2D Place = Map.Apply(GetMiddle(Object));
				Count += Objects.ContainsByPredicate([&](const FWorldBuilderObject& Other)
				{
					return Other.CatalogId == Object.CatalogId && FVector2D::Distance(GetMiddle(Other), Place) <= ReachCm;
				}) ? 0 : 1;
			}
		}
		return Count;
	}

	bool GetIsEvenGround(const FWorldBuilderTerrainData& Data, const bool bIsFlip)
	{
		const FIntPoint Count = Data.GetVertexCount();
		for (int32 Index = 0; Index < Count.X * Count.Y; ++Index)
		{
			const int32 X = Index % Count.X;
			const int32 Y = Index / Count.X;
			const int32 Other = (bIsFlip ? Y : Count.Y - 1 - Y) * Count.X + Count.X - 1 - X;
			int32 Weight = 0;
			bool bIsEven = Data.GetHeights()[Index] == Data.GetHeights()[Other];
			for (int32 Layer = 0; Layer < Data.GetLayerCount(); ++Layer)
			{
				Weight += Data.GetWeights(Layer)[Index];
				bIsEven &= Data.GetWeights(Layer)[Index] == Data.GetWeights(Layer)[Other];
			}
			if (not bIsEven || Weight != FWorldBuilderTerrainData::FullWeight)
			{
				return false;
			}
		}
		return true;
	}

	/** @return The mission as it comes out of a map file: positions are floats there and loading numbers the keys anew. */
	FWorldBuilderMission AsSaved(const FWorldBuilderDocument& Document)
	{
		FWorldBuilderMission Mission = Document.Mission;
		TMap<int32, int32> NewKeys;
		for (const FWorldBuilderObject& Object : Document.Objects)
		{
			NewKeys.Add(Object.Key, NewKeys.Num() + 1);
		}
		const auto Round = [](FVector2D& Position) { Position = FVector2D(FVector2f(Position)); };
		for (FWorldBuilderGroup& Group : Mission.Groups)
		{
			const int32 NewKey = NewKeys.Num() + 1;
			NewKeys.Add(Group.Key, NewKey);
			Group.Key = NewKey;
			Round(Group.Position);
			for (FWorldBuilderStop& Stop : Group.Route)
			{
				Round(Stop.Position);
			}
		}
		for (FWorldBuilderPoint& Point : Mission.Points)
		{
			const int32 NewKey = NewKeys.Num() + 1;
			NewKeys.Add(Point.Key, NewKey);
			Point.Key = NewKey;
			Round(Point.Position);
			Round(Point.HalfSize);
		}
		for (FWorldBuilderGroup& Group : Mission.Groups)
		{
			Group.ForEachPlace([&NewKeys](FVector2D&, int32& PointKey)
			{
				PointKey = PointKey == INDEX_NONE ? INDEX_NONE : NewKeys.FindRef(PointKey);
			});
		}
		for (FWorldBuilderObjective& Objective : Mission.Objectives)
		{
			Objective.PointKey = Objective.PointKey == INDEX_NONE ? INDEX_NONE : NewKeys.FindRef(Objective.PointKey);
			for (int32& Target : Objective.Targets)
			{
				Target = NewKeys.FindRef(Target);
			}
		}
		const auto Renumber = [&NewKeys](int32& Key) { Key = Key == INDEX_NONE ? INDEX_NONE : NewKeys.FindRef(Key); };
		for (FWorldBuilderTrigger& Trigger : Mission.Triggers)
		{
			Renumber(Trigger.PointKey);
			Renumber(Trigger.TargetKey);
			Renumber(Trigger.RevealedKey);
			Algo::ForEach(Trigger.Forces, Renumber);
		}
		return Mission;
	}

	TArray<FWorldBuilderIssue> ListIssues(const UWorldBuilderEditor& Editor)
	{
		return WorldBuilderValidation::Check(*Editor.GetDocument(), *Editor.GetTerrain(), *Editor.GetCatalog(),
		                                     [&Editor](const FName Id) { return Editor.GetObjectRadius(Id); });
	}

	constexpr double SettleSeconds = 4.0;
	constexpr int32 FramesBeforePicture = 40;
	constexpr int32 FramesAfterPicture = 10;
	constexpr int32 FramesBetweenSteps = 3;
	constexpr float HoldSeconds = 0.5f;
	constexpr double GridSpacingCm = 2600.0;
	constexpr int32 FuzzSeed = 1945;

	bool GetHasError(const TArray<FWorldBuilderIssue>& Issues)
	{
		return not WorldBuilderValidation::GetCanPlay(Issues);
	}
}

bool UWorldBuilderEditorTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* const World = Cast<UWorld>(Outer);
	return IsValid(World) && World->IsGameWorld()
		&& FParse::Param(FCommandLine::Get(), WorldBuilderEditorTestPrivate::TestSwitch);
}

TStatId UWorldBuilderEditorTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderEditorTestSubsystem, STATGROUP_Tickables);
}

void UWorldBuilderEditorTestSubsystem::Check(const bool bCondition, const FString& Name, const FString& Details)
{
	M_FailedChecks += bCondition ? 0 : 1;
	UE_LOG(LogRTSWorldBuilderTest, Display, TEXT("RTS_WORLDBUILDER_TEST check %s %s | %s"),
	       bCondition ? TEXT("ok") : TEXT("FAILED"), *Name, *Details);
}

void UWorldBuilderEditorTestSubsystem::Tick(const float DeltaTime)
{
	using namespace WorldBuilderEditorTestPrivate;
	if (not GetWorld()->HasBegunPlay())
	{
		return;
	}
	M_StartSeconds = M_StartSeconds > 0.0 ? M_StartSeconds : FPlatformTime::Seconds();
	if (FPlatformTime::Seconds() - M_StartSeconds < SettleSeconds)
	{
		return;
	}
	if (M_Steps.IsEmpty())
	{
		GEngine->Exec(GetWorld(), TEXT("DisableAllScreenMessages"));
		AddSteps();
	}
	if (not M_Steps.IsValidIndex(M_NextStep))
	{
		UE_LOG(LogRTSWorldBuilderTest, Display, TEXT("RTS_WORLDBUILDER_TEST RESULT %s failed_checks=%d"),
		       M_FailedChecks == 0 ? TEXT("PASS") : TEXT("FAIL"), M_FailedChecks);
		FPlatformMisc::RequestExit(false);
		return;
	}
	const FStep& Step = M_Steps[M_NextStep];
	if (M_FramesInStep == 0)
	{
		UE_LOG(LogRTSWorldBuilderTest, Display, TEXT("RTS_WORLDBUILDER_TEST step %s"), *Step.Name);
		Step.Run();
	}
	++M_FramesInStep;
	const bool bIsDone = Step.bPicture ? TakePicture(Step.Name) : M_FramesInStep >= FramesBetweenSteps;
	if (bIsDone)
	{
		M_FramesInStep = 0;
		++M_NextStep;
	}
}

bool UWorldBuilderEditorTestSubsystem::TakePicture(const FString& Name)
{
	using namespace WorldBuilderEditorTestPrivate;
	FString Folder;
	if (not FParse::Value(FCommandLine::Get(), ShotsArgument, Folder))
	{
		return true;
	}
	if (M_FramesInStep == FramesBeforePicture)
	{
		constexpr bool bShowUI = true;
		WorldBuilderTestChecks::RequestPicture(FPaths::Combine(Folder, Name + TEXT(".png")), bShowUI);
	}
	return M_FramesInStep >= FramesBeforePicture + FramesAfterPicture;
}

void UWorldBuilderEditorTestSubsystem::AddSteps()
{
	const AWorldBuilderController* const Controller = Cast<AWorldBuilderController>(GetWorld()->GetFirstPlayerController());
	M_Editor = IsValid(Controller) ? Controller->GetEditor() : nullptr;
	M_Widget = IsValid(Controller) ? Controller->GetBuilderWidget() : nullptr;
	const bool bIsReady = IsValid(M_Editor) && M_Editor->GetIsReady() && IsValid(M_Widget);
	Check(bIsReady, TEXT("builder_opens"));
	if (not bIsReady)
	{
		M_Steps.Add({TEXT("stop"), [] {}, false});
		return;
	}
	constexpr bool bPicture = true;
	const auto SetTool = [this](const EWorldBuilderTool Tool)
	{
		M_Editor->GetSettings().Tool = Tool;
		M_Editor->ApplySettings();
	};
	M_Steps.Add({TEXT("01_open"), [] {}, bPicture});
	M_Steps.Add({TEXT("02_sculpt"), [this] { StepSculpt(); }, bPicture});
	M_Steps.Add({TEXT("03_paint"), [this] { StepPaint(); }, bPicture});
	M_Steps.Add({TEXT("04_objects"), [this] { StepEveryObject(); }, bPicture});
	M_Steps.Add({TEXT("05_edit_objects"), [this] { StepEditObjects(); }, bPicture});
	M_Steps.Add({TEXT("05b_paste"), [this] { StepCopyAndPaste(); M_Widget->ToggleCategoryList(); }, bPicture});
	M_Steps.Add({TEXT("05c_search"), [this] { M_Widget->ToggleCategoryList(); M_Widget->SearchObjects(TEXT("tree")); }, bPicture});
	M_Steps.Add({TEXT("clear"), [this] { StepClearObjects(); }, false});
	M_Steps.Add({TEXT("06_scatter"), [this] { StepScatter(); }, bPicture});
	M_Steps.Add({TEXT("07_starts"), [this] { StepStarts(); }, bPicture});
	M_Steps.Add({TEXT("07b_start_closeup"), [this] { LookAt(FVector2D(-22000.0, 0.0)); }, bPicture});
	M_Steps.Add({TEXT("08_check"), [this] { LookAt(FVector2D::ZeroVector); M_Widget->OpenCheckDialog(); }, bPicture});
	M_Steps.Add({TEXT("blocked"), [this] { M_Widget->CloseDialog(); StepBlockedStarts(); }, false});
	M_Steps.Add({TEXT("mirror"), [this] { StepMirror(); }, false});
	M_Steps.Add({TEXT("08b_mirror_options"), [this, SetTool] { SetTool(EWorldBuilderTool::Sculpt); M_Widget->OpenMirrorDialog(); }, bPicture});
	M_Steps.Add({TEXT("08c_mirror_four"), [this] { StepMirrorFour(); }, bPicture});
	M_Steps.Add({TEXT("mirror_undo"), [this] { M_Widget->CloseDialog(); M_Editor->Undo(); }, false});
	M_Steps.Add({TEXT("09_light"), [this, SetTool] { SetTool(EWorldBuilderTool::Light); StepLight(); }, bPicture});
	M_Steps.Add({TEXT("10_map"), [this, SetTool]
	{
		Check(not M_Widget->GetHasEnemyTools(), TEXT("skirmish_hides_enemy_tools"));
		SetTool(EWorldBuilderTool::Map);
	}, bPicture});
	M_Steps.Add({TEXT("11_new_kind"), [this] { M_Widget->OpenNewMapDialog(); StepToolsOfKinds(); }, bPicture});
	M_Steps.Add({TEXT("11b_new_details"), [this] { M_Widget->ShowNewMapDetails(EWorldBuilderMapType::Coop); }, bPicture});
	M_Steps.Add({TEXT("12_play_map"), [this] { M_Widget->CloseDialog(); StepBuildPlayMap(); }, bPicture});
	M_Steps.Add({TEXT("save"), [this] { StepSaveAndLoad(); }, false});
	M_Steps.Add({TEXT("13_load"), [this] { M_Widget->OpenLoadDialog(); }, bPicture});
	M_Steps.Add({TEXT("14_mission_enemy"), [this] { M_Widget->CloseDialog(); StepMissionForces(); }, bPicture});
	M_Steps.Add({TEXT("14b_points"), [this] { StepPoints(); }, bPicture});
	M_Steps.Add({TEXT("14c_route"), [this] { StepRoutePanel(); }, bPicture});
	M_Steps.Add({TEXT("14d_mirror_forces"), [this] { StepMirrorForces(); }, bPicture});
	M_Steps.Add({TEXT("mirror_forces_undo"), [this] { M_Widget->CloseDialog(); LookAt(FVector2D::ZeroVector); }, false});
	M_Steps.Add({TEXT("14e_regions"), [this] { StepRegions(); }, bPicture});
	M_Steps.Add({TEXT("15_mission_objectives"), [this] { StepMissionObjectives(); }, bPicture});
	M_Steps.Add({TEXT("15b_other_objectives"), [this] { StepOtherObjectives(); }, bPicture});
	M_Steps.Add({TEXT("15c_triggers"), [this] { StepTriggers(); }, bPicture});
	M_Steps.Add({TEXT("15d_trigger_message"), [this] { constexpr float Half = 0.5f; M_Widget->ScrollPanel(Half); }, bPicture});
	M_Steps.Add({TEXT("15e_trigger_effects"), [this] { constexpr float End = 1.0f; M_Widget->ScrollPanel(End); }, bPicture});
	M_Steps.Add({TEXT("trigger_rules"), [this] { StepTriggerRules(); }, false});
	M_Steps.Add({TEXT("16_mission_enemy_ai"), [this] { LookAt(FVector2D::ZeroVector); StepMissionEnemyAI(); }, bPicture});
	M_Steps.Add({TEXT("16a_player_settings"), [this] { StepPlayerRules(); }, bPicture});
	M_Steps.Add({TEXT("16b_change_kind"), [this] { StepChangeKind(); }, bPicture});
	M_Steps.Add({TEXT("close_question"), [this] { M_Widget->CloseDialog(); }, false});
	M_Steps.Add({TEXT("save_mission"), [this] { StepSaveMission(); }, false});
	M_Steps.Add({TEXT("damaged"), [this] { StepDamagedFiles(); }, false});
	M_Steps.Add({TEXT("17_coop"), [this, SetTool] { SetTool(EWorldBuilderTool::Objects); StepClearObjects(); StepBuildCoopMap(); }, bPicture});
	M_Steps.Add({TEXT("save_coop"), [this] { StepSaveCoopMap(); }, false});
	M_Steps.Add({TEXT("18_skirmish"), [this, SetTool] { SetTool(EWorldBuilderTool::Objects); StepClearObjects(); StepBuildSkirmishMap(); }, bPicture});
	M_Steps.Add({TEXT("save_skirmish"), [this] { StepSaveSkirmishMap(); }, false});
}

float UWorldBuilderEditorTestSubsystem::GetHeightAt(const FVector2D& Position) const
{
	return M_Editor->GetTerrain()->GetGroundZ(FVector(Position, 0.0));
}

void UWorldBuilderEditorTestSubsystem::Stroke(const FVector2D& From, const FVector2D& To, const bool bShift)
{
	const auto MakePointer = [this, bShift](const FVector2D& Position)
	{
		FWorldBuilderPointer Pointer;
		Pointer.bIsOnGround = true;
		Pointer.Ground = FVector(Position, GetHeightAt(Position));
		constexpr double EyeHeight = 5000.0;
		Pointer.RayStart = Pointer.Ground + FVector(0.0, 0.0, EyeHeight);
		Pointer.RayDirection = FVector::DownVector;
		Pointer.bShift = bShift;
		return Pointer;
	};
	M_Editor->PressPrimary(MakePointer(From));
	M_Editor->HoldPrimary(MakePointer(From), WorldBuilderEditorTestPrivate::HoldSeconds);
	M_Editor->HoldPrimary(MakePointer(To), WorldBuilderEditorTestPrivate::HoldSeconds);
	M_Editor->ReleasePrimary(MakePointer(To));
}

void UWorldBuilderEditorTestSubsystem::Place(const FName Id, const FVector2D& Position, const float Yaw)
{
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Objects;
	Settings.PlaceId = Id;
	Settings.PlaceYaw = Yaw;
	Settings.bScatter = false;
	Stroke(Position, Position);
	Settings.PlaceId = NAME_None;
}

void UWorldBuilderEditorTestSubsystem::StepSculpt()
{
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Sculpt;
	Settings.SculptMode = EWorldBuilderSculptMode::Raise;
	Settings.RadiusM = 25.f;
	Settings.Strength = 1.f;
	const FVector2D Hill(3000.0, 2500.0);
	const FVector2D Pit(3000.0, -3500.0);
	Stroke(Hill, Hill);
	constexpr bool bShift = true;
	Stroke(Pit, Pit, bShift);
	const float HillZ = GetHeightAt(Hill);
	Check(HillZ > 500.f, TEXT("raise"), FString::SanitizeFloat(HillZ));
	Check(GetHeightAt(Pit) < -500.f, TEXT("shift_lowers"), FString::SanitizeFloat(GetHeightAt(Pit)));
	const TArray<float> Heights = M_Editor->GetTerrain()->GetData().GetHeights();
	M_Editor->Undo();
	M_Editor->Undo();
	Check(FMath::IsNearlyZero(GetHeightAt(Hill)) && FMath::IsNearlyZero(GetHeightAt(Pit)), TEXT("undo_terrain"));
	M_Editor->Redo();
	M_Editor->Redo();
	Check(M_Editor->GetTerrain()->GetData().GetHeights() == Heights, TEXT("redo_terrain"));
	Settings.SculptMode = EWorldBuilderSculptMode::Ramp;
	Settings.RadiusM = 8.f;
	const FVector2D RampEnd(-3000.0, 2500.0);
	Stroke(Hill, RampEnd);
	const float MiddleZ = GetHeightAt((Hill + RampEnd) * 0.5);
	Check(FMath::IsNearlyEqual(MiddleZ, HillZ * 0.5f, HillZ * 0.15f), TEXT("ramp"), FString::SanitizeFloat(MiddleZ));
	Settings.SculptMode = EWorldBuilderSculptMode::Raise;
}

void UWorldBuilderEditorTestSubsystem::StepPaint()
{
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Paint;
	Settings.PaintLayer = 2;
	Settings.RadiusM = 15.f;
	const FVector2D Spot(-1500.0, -1500.0);
	Stroke(Spot, Spot);
	const FWorldBuilderTerrainData& Data = M_Editor->GetTerrain()->GetData();
	const FVector2D Vertex = M_Editor->GetTerrain()->WorldToVertex(FVector(Spot, 0.0));
	const int32 Index = Data.GetVertexIndex(FMath::RoundToInt32(Vertex.X), FMath::RoundToInt32(Vertex.Y));
	Check(Data.GetDominantLayer(Index) == Settings.PaintLayer, TEXT("paint"));
	M_Editor->PaintSteepGround(1, 20.f);
	const UWorldBuilderCatalog& Catalog = *M_Editor->GetCatalog();
	const FWorldBuilderLandscapeTheme* const Landscape = Catalog.FindLandscape(M_Editor->GetDocument()->Header.LandscapeId);
	FString Missing;
	for (const FName Layer : Data.GetLayerNames())
	{
		Missing += Landscape && Landscape->LayerDisplayNames.Contains(Layer) ? FString() : Layer.ToString() + TEXT(" ");
	}
	Check(Missing.IsEmpty(), TEXT("every_layer_has_a_name"), Missing);
	M_Editor->ApplySettings();
}

void UWorldBuilderEditorTestSubsystem::StepEveryObject()
{
	using namespace WorldBuilderEditorTestPrivate;
	const TArray<FWorldBuilderCatalogEntry>& Entries = M_Editor->GetCatalog()->Entries;
	const int32 Columns = FMath::CeilToInt32(FMath::Sqrt(static_cast<float>(Entries.Num())));
	FString Empty;
	FString OffCentre;
	const double StartTime = FPlatformTime::Seconds();
	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		const FVector2D Cell(Index / Columns - Columns / 2, Index % Columns - Columns / 2);
		Place(Entries[Index].Id, Cell * GridSpacingCm);
		const FBox Bounds = M_Editor->GetStage()->GetObjectBounds(Entries[Index].Id);
		Empty += Bounds.IsValid ? FString() : Entries[Index].Id.ToString() + TEXT(" ");
		constexpr double FarCm = 3000.0;
		const bool bIsOff = Bounds.IsValid && (FMath::Abs(Bounds.GetCenter().X) > FarCm || FMath::Abs(Bounds.GetCenter().Y) > FarCm
			|| Bounds.Min.Z > 200.0 || Bounds.Max.Z < 0.0);
		OffCentre += bIsOff ? FString::Printf(TEXT("%s(%s) "), *Entries[Index].Id.ToString(), *Bounds.ToString()) : FString();
	}
	UE_LOG(LogRTSWorldBuilderTest, Display, TEXT("RTS_WORLDBUILDER_TEST loaded %d objects in %.1f s"), Entries.Num(),
	       FPlatformTime::Seconds() - StartTime);
	Check(M_Editor->GetDocument()->Objects.Num() == Entries.Num(), TEXT("place_every_object"),
	      FString::FromInt(M_Editor->GetDocument()->Objects.Num()));
	Check(Empty.IsEmpty(), TEXT("every_object_is_visible"), Empty);
	Check(OffCentre.IsEmpty(), TEXT("every_object_stands_at_its_pivot"), OffCentre);
	M_Editor->ApplySettings();
}

void UWorldBuilderEditorTestSubsystem::StepEditObjects()
{
	const FWorldBuilderObject First = M_Editor->GetDocument()->Objects[0];
	const int32 Count = M_Editor->GetDocument()->Objects.Num();
	M_Editor->GetSettings().PlaceId = NAME_None;
	const FVector2D Moved = First.Position + FVector2D(500.0, 700.0);
	Stroke(First.Position, Moved);
	Check(M_Editor->GetSelection().Contains(First.Key), TEXT("click_selects"));
	Check(M_Editor->GetDocument()->FindObject(First.Key)->Position.Equals(Moved, 1.0), TEXT("drag_moves"));
	M_Editor->RotateSelection(45.f);
	Check(FMath::IsNearlyEqual(M_Editor->GetDocument()->FindObject(First.Key)->Yaw, FMath::Fmod(First.Yaw + 45.f, 360.f), 0.1f),
	      TEXT("rotate"));
	M_Editor->DuplicateSelection();
	Check(M_Editor->GetDocument()->Objects.Num() == Count + 1, TEXT("duplicate"));
	M_Editor->DeleteSelection();
	Check(M_Editor->GetDocument()->Objects.Num() == Count, TEXT("delete"));
	for (int32 Step = 0; Step < 4; ++Step)
	{
		M_Editor->Undo();
	}
	const FWorldBuilderObject* const Restored = M_Editor->GetDocument()->FindObject(First.Key);
	Check(Restored && *Restored == First && M_Editor->GetDocument()->Objects.Num() == Count, TEXT("undo_objects"));
	M_Editor->SelectAll();
	Check(M_Editor->GetSelection().Num() == Count, TEXT("select_all"));
}

void UWorldBuilderEditorTestSubsystem::StepToolsOfKinds()
{
	const EWorldBuilderTool MissionTools[] = {
		EWorldBuilderTool::Enemy, EWorldBuilderTool::Objectives, EWorldBuilderTool::EnemyAI, EWorldBuilderTool::Triggers
	};
	for (const EWorldBuilderTool Tool : MissionTools)
	{
		const bool bIsRight = not WorldBuilderTools::Get(EWorldBuilderMapType::Skirmish).Contains(Tool)
			&& WorldBuilderTools::Get(EWorldBuilderMapType::Mission).Contains(Tool)
			&& WorldBuilderTools::Get(EWorldBuilderMapType::Coop).Contains(Tool);
		Check(bIsRight, TEXT("tools_fit_the_kind_of_map"));
	}
}

void UWorldBuilderEditorTestSubsystem::StepCopyAndPaste()
{
	const TArray<FWorldBuilderObject>& Objects = M_Editor->GetDocument()->Objects;
	const int32 Before = Objects.Num();
	const int32 Selected = M_Editor->GetSelection().Num();
	const FVector2D Target(3000.0, 3000.0);
	M_Editor->CopySelection();
	M_Editor->PasteObjects(Target);
	Check(Selected > 0 && Objects.Num() == Before + Selected, TEXT("paste_objects"), FString::FromInt(Selected));
	Check(M_Editor->GetSelection().Num() == Selected, TEXT("paste_selects"));
	const bool bIsAtTarget = Selected != 1 || Objects.Last().Position.Equals(Target, 1.0);
	Check(bIsAtTarget, TEXT("paste_at_the_mouse"));
	M_Editor->Undo();
	Check(Objects.Num() == Before, TEXT("undo_paste"));
	M_Editor->Redo();
}

void UWorldBuilderEditorTestSubsystem::StepChangeKind()
{
	Check(M_Widget->GetHasEnemyTools(), TEXT("mission_shows_enemy_tools"));
	const FWorldBuilderMission Before = M_Editor->GetDocument()->Mission;
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->GetSettings().PlaceId = TEXT("enemy_barracks");
	M_Editor->SetMapType(EWorldBuilderMapType::Skirmish);
	Check(M_Editor->GetSettings().PlaceId.IsNone(), TEXT("skirmish_puts_enemy_building_down"));
	Check(M_Editor->GetSettings().Tool == EWorldBuilderTool::Map, TEXT("skirmish_leaves_enemy_tool"));
	M_Editor->SetMapType(EWorldBuilderMapType::Mission);
	Check(M_Editor->GetDocument()->Mission == Before, TEXT("change_of_kind_keeps_mission"));
	M_Widget->ChooseMapType(EWorldBuilderMapType::Skirmish);
	const bool bAsks = M_Widget->GetIsDialogOpen() && M_Editor->GetDocument()->Header.Type == EWorldBuilderMapType::Mission;
	Check(bAsks, TEXT("change_to_skirmish_asks"));
}

void UWorldBuilderEditorTestSubsystem::StepClearObjects()
{
	M_Editor->SelectAll();
	M_Editor->DeleteSelection();
	Check(M_Editor->GetDocument()->Objects.IsEmpty(), TEXT("delete_all"));
}

void UWorldBuilderEditorTestSubsystem::StepScatter()
{
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	const FWorldBuilderCatalogEntry* const Tree = M_Editor->GetCatalog()->Entries.FindByPredicate(
		[](const FWorldBuilderCatalogEntry& Entry) { return Entry.Category == EWorldBuilderCategory::Trees && Entry.bCanScatter; });
	Check(Tree != nullptr, TEXT("scatter_has_trees"));
	if (not Tree)
	{
		return;
	}
	Settings.Tool = EWorldBuilderTool::Objects;
	Settings.PlaceId = Tree->Id;
	Settings.bScatter = true;
	Settings.bRandomYaw = true;
	Settings.RadiusM = 25.f;
	Settings.ScatterDensity = 1.f;
	M_Widget->ShowCategory(EWorldBuilderCategory::Trees);
	const FVector2D Forest(-1000.0, 0.0);
	Stroke(Forest, Forest);
	const int32 Count = M_Editor->GetDocument()->Objects.Num();
	Check(Count > 5, TEXT("scatter"), FString::FromInt(Count));
	constexpr bool bShift = true;
	Stroke(Forest, Forest, bShift);
	Check(M_Editor->GetDocument()->Objects.IsEmpty(), TEXT("scatter_erases"));
	M_Editor->Undo();
	Check(M_Editor->GetDocument()->Objects.Num() == Count, TEXT("undo_scatter"));
	M_Editor->ApplySettings();
}

void UWorldBuilderEditorTestSubsystem::LookAt(const FVector2D& Position) const
{
	if (AWorldBuilderCameraPawn* const Camera = GetWorld()->GetFirstPlayerController()->GetPawn<AWorldBuilderCameraPawn>())
	{
		Camera->LookAt(Position);
	}
}

void UWorldBuilderEditorTestSubsystem::StepStarts()
{
	const auto GetRadius = [this](const FName Id) { return M_Editor->GetObjectRadius(Id); };
	M_Editor->GetSettings().PlaceId = NAME_None;
	M_Editor->GetSettings().bScatter = false;
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Starts;
	const auto Validate = [this, &GetRadius]
	{
		return WorldBuilderValidation::Check(*M_Editor->GetDocument(), *M_Editor->GetTerrain(), *M_Editor->GetCatalog(), GetRadius);
	};
	Check(WorldBuilderEditorTestPrivate::GetHasError(Validate()), TEXT("map_without_starts_is_refused"));
	const FVector2D South(-22000.0, 0.0);
	const FVector2D North(22000.0, 0.0);
	Stroke(South, South);
	Stroke(North, North);
	Check(M_Editor->GetDocument()->Header.Starts.Num() == 2, TEXT("place_starts"));
	const TArray<FWorldBuilderIssue> Issues = Validate();
	Check(not WorldBuilderEditorTestPrivate::GetHasError(Issues), TEXT("map_with_starts_can_play"),
	      Issues.IsEmpty() ? FString() : Issues[0].Text.ToString());
	Check(Issues.Num() > 0, TEXT("missing_resources_are_advice"), FString::FromInt(Issues.Num()));
}

void UWorldBuilderEditorTestSubsystem::StepBlockedStarts()
{
	// A wall of ground right across the map.
	FWorldBuilderToolSettings& Settings = M_Editor->GetSettings();
	Settings.Tool = EWorldBuilderTool::Sculpt;
	Settings.Shape = EWorldBuilderBrushShape::Square;
	Settings.Falloff = 0.f;
	Settings.RadiusM = 10.f;
	const double Half = M_Editor->GetDocument()->Header.GetHalfExtentCm();
	int32 Strokes = 0;
	for (double Y = -Half; Y <= Half; Y += 1500.0)
	{
		Stroke(FVector2D(10000.0, Y), FVector2D(10000.0, Y));
		++Strokes;
	}
	const TArray<FWorldBuilderIssue> Issues = WorldBuilderValidation::Check(
		*M_Editor->GetDocument(), *M_Editor->GetTerrain(), *M_Editor->GetCatalog(),
		[this](const FName Id) { return M_Editor->GetObjectRadius(Id); });
	Check(WorldBuilderEditorTestPrivate::GetHasError(Issues), TEXT("cut_off_start_is_refused"));
	for (int32 Index = 0; Index < Strokes; ++Index)
	{
		M_Editor->Undo();
	}
	Settings.Shape = EWorldBuilderBrushShape::Circle;
	Settings.Falloff = 0.6f;
	Check(FMath::IsNearlyZero(GetHeightAt(FVector2D(10000.0, 0.0)), 1.f), TEXT("undo_many"));
}

void UWorldBuilderEditorTestSubsystem::CheckMirroredObjects(const TCHAR* Name)
{
	const int32 Total = M_Editor->GetDocument()->Objects.Num();
	const int32 Alone = WorldBuilderEditorTestPrivate::CountWithoutPartner(*M_Editor);
	Check(Total > 0 && Alone == 0, Name, FString::Printf(TEXT("%d objects, %d without a partner"), Total, Alone));
}

void UWorldBuilderEditorTestSubsystem::StepMirror()
{
	const TArray<float> Before = M_Editor->GetTerrain()->GetData().GetHeights();
	const int32 ObjectsBefore = M_Editor->GetDocument()->Objects.Num();
	const auto GetGround = [this]() -> const FWorldBuilderTerrainData& { return M_Editor->GetTerrain()->GetData(); };
	Check(M_Editor->Mirror().IsEmpty(), TEXT("mirror"));
	Check(WorldBuilderEditorTestPrivate::GetIsEvenGround(GetGround(), false), TEXT("mirror_terrain"));
	CheckMirroredObjects(TEXT("mirror_objects"));
	Check(M_Editor->GetDocument()->Header.Starts.Num() == 2, TEXT("mirror_starts"));
	const TArray<float> Mirrored = GetGround().GetHeights();
	const int32 MirroredObjects = M_Editor->GetDocument()->Objects.Num();
	Check(not M_Editor->Mirror().IsEmpty() && GetGround().GetHeights() == Mirrored
	      && M_Editor->GetDocument()->Objects.Num() == MirroredObjects, TEXT("mirror_twice_changes_nothing"));
	M_Editor->Undo();
	Check(M_Editor->GetTerrain()->GetData().GetHeights() == Before
	      && M_Editor->GetDocument()->Objects.Num() == ObjectsBefore, TEXT("undo_mirror"));
}

void UWorldBuilderEditorTestSubsystem::StepMirrorFour()
{
	const FWorldBuilderMirrorOptions Usual = M_Editor->GetMirrorOptions();
	FWorldBuilderMirrorOptions Options = Usual;
	Options.bHeights = Options.bPaint = Options.bObjects = Options.bStarts = false;
	M_Editor->SetMirrorOptions(Options);
	const bool bCouldUndo = M_Editor->GetHistory().GetCanUndo();
	Check(not M_Editor->Mirror().IsEmpty() && M_Editor->GetHistory().GetCanUndo() == bCouldUndo, TEXT("mirror_nothing_is_refused"));

	Options = Usual;
	Options.Way = EWorldBuilderMirrorWay::TurnFour;
	M_Editor->SetMirrorOptions(Options);
	Check(M_Editor->Mirror().IsEmpty() && WorldBuilderEditorTestPrivate::CountStarts(*M_Editor) == 4, TEXT("mirror_makes_four_starts"),
	      FString::FromInt(WorldBuilderEditorTestPrivate::CountStarts(*M_Editor)));
	M_Editor->Undo();
	Check(WorldBuilderEditorTestPrivate::CountStarts(*M_Editor) == 2, TEXT("undo_mirror_starts"));

	Options.Way = EWorldBuilderMirrorWay::FlipFour;
	Options.Side = EWorldBuilderMirrorSide::SouthWest;
	Options.SeamM = 0.f;
	M_Editor->SetMirrorOptions(Options);
	M_Editor->Mirror();
	CheckMirroredObjects(TEXT("mirror_four_objects"));
	const FWorldBuilderTerrainData& Ground = M_Editor->GetTerrain()->GetData();
	const bool bIsEven = WorldBuilderEditorTestPrivate::GetIsEvenGround(Ground, false)
		&& WorldBuilderEditorTestPrivate::GetIsEvenGround(Ground, true);
	Check(bIsEven, TEXT("mirror_four_terrain"));
	M_Widget->OpenMirrorDialog();
}

void UWorldBuilderEditorTestSubsystem::StepLight()
{
	FWorldBuilderLighting Lighting;
	Lighting.bIsCustom = true;
	Lighting.SunHeight = 20.f;
	Lighting.SunYaw = 120.f;
	M_Editor->SetLighting(Lighting, true);
	Check(M_Editor->GetDocument()->Lighting == Lighting, TEXT("light"));
}

void UWorldBuilderEditorTestSubsystem::StepBuildPlayMap()
{
	const FVector2D Resources[] = {FVector2D(-18000.0, 5000.0), FVector2D(-17000.0, -5000.0), FVector2D(-22000.0, 8000.0)};
	Place(TEXT("radixite_crystal_large"), Resources[0]);
	Place(TEXT("radixite_crystal_large"), Resources[2]);
	Place(TEXT("metal_hematite"), Resources[1]);
	Place(TEXT("garrison_bunker_1"), FVector2D(-6000.0, 6000.0), 90.f);
	Place(TEXT("supply_crane"), FVector2D(-9000.0, -9000.0));
	// Everything that builds its meshes only once a match runs.
	const FName LateBuilders[] = {
		TEXT("pumpkin_patch"), TEXT("vineyard"), TEXT("wheat_field"), TEXT("burnt_wheat"),
		TEXT("dead_brush"), TEXT("dry_grass"), TEXT("thistles"), TEXT("brambles"), TEXT("bracken"), TEXT("broom"),
		TEXT("tussock"), TEXT("bilberry"), TEXT("dogwood"), TEXT("heath"), TEXT("rowan")
	};
	constexpr double LateSpacingCm = 3500.0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(LateBuilders); ++Index)
	{
		Place(LateBuilders[Index], FVector2D(-28000.0, (Index - 8) * LateSpacingCm));
	}
	M_Editor->SetMirrorOptions(FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Skirmish));
	M_Editor->Mirror();
	M_Editor->GetMutableDocument()->Header.Name = WorldBuilderEditorTestPrivate::TestMapName;
	const TArray<FWorldBuilderIssue> Issues = WorldBuilderValidation::Check(
		*M_Editor->GetDocument(), *M_Editor->GetTerrain(), *M_Editor->GetCatalog(),
		[this](const FName Id) { return M_Editor->GetObjectRadius(Id); });
	Check(Issues.IsEmpty(), TEXT("play_map_has_no_issues"), Issues.IsEmpty() ? FString() : Issues[0].Text.ToString());
	M_Editor->ApplySettings();
}

void UWorldBuilderEditorTestSubsystem::StepSaveAndLoad()
{
	DeleteMapsNamed(WorldBuilderEditorTestPrivate::TestMapName);
	const double StartTime = FPlatformTime::Seconds();
	Check(M_Widget->Save(), TEXT("save"), FString::Printf(TEXT("%.0f ms"), (FPlatformTime::Seconds() - StartTime) * 1000.0));
	const FWorldBuilderDocument& Saved = *M_Editor->GetDocument();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = WorldBuilderMapLibrary::LoadById(Saved.Header.Id, Error);
	Check(Loaded.IsValid(), TEXT("load"), Error.ToString());
	if (not Loaded.IsValid())
	{
		return;
	}
	float LargestError = 0.f;
	for (int32 Index = 0; Index < Saved.Terrain.GetHeights().Num(); ++Index)
	{
		LargestError = FMath::Max(LargestError, FMath::Abs(Saved.Terrain.GetHeights()[Index] - Loaded->Terrain.GetHeights()[Index]));
	}
	Check(LargestError <= 0.26f, TEXT("load_heights"), FString::SanitizeFloat(LargestError));
	bool bWeightsMatch = Saved.Terrain.GetLayerNames() == Loaded->Terrain.GetLayerNames();
	for (int32 Layer = 0; bWeightsMatch && Layer < Saved.Terrain.GetLayerCount(); ++Layer)
	{
		bWeightsMatch = Saved.Terrain.GetWeights(Layer) == Loaded->Terrain.GetWeights(Layer);
	}
	Check(bWeightsMatch, TEXT("load_paint"));
	bool bObjectsMatch = Saved.Objects.Num() == Loaded->Objects.Num();
	for (int32 Index = 0; bObjectsMatch && Index < Saved.Objects.Num(); ++Index)
	{
		constexpr double PositionTolerance = 0.1;
		bObjectsMatch = Saved.Objects[Index].CatalogId == Loaded->Objects[Index].CatalogId
			&& Saved.Objects[Index].Position.Equals(Loaded->Objects[Index].Position, PositionTolerance)
			&& Saved.Objects[Index].Yaw == Loaded->Objects[Index].Yaw;
	}
	Check(bObjectsMatch, TEXT("load_objects"), FString::FromInt(Loaded->Objects.Num()));
	Check(Loaded->Header.Starts.Num() == Saved.Header.Starts.Num() && Loaded->Lighting == Saved.Lighting
	      && Loaded->Header.PreviewPng.Num() > 0, TEXT("load_header"));
}

void UWorldBuilderEditorTestSubsystem::DeleteMapsNamed(const FString& Name) const
{
	for (const FWorldBuilderMapFile& File : WorldBuilderMapLibrary::ListMaps())
	{
		if (File.Header.Name == Name)
		{
			WorldBuilderMapLibrary::Delete(File.Header.Id);
		}
	}
}

int32 UWorldBuilderEditorTestSubsystem::PlacePoint(const FString& Name, const FVector2D& Position)
{
	constexpr bool bIsFinal = true;
	Stroke(Position, Position);
	M_Editor->GetMission().RenameSelectedPoint(Name, bIsFinal);
	return M_Editor->GetMission().GetSelectedPointKey();
}

int32 UWorldBuilderEditorTestSubsystem::PlaceGroup(const EWorldBuilderGroupType Type, const FVector2D& Position)
{
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	Mission.ClearSelection();
	Mission.StartPlacing(Type);
	Stroke(Position, Position);
	return Mission.GetSelectedKey();
}

void UWorldBuilderEditorTestSubsystem::StepMissionForces()
{
	using namespace WorldBuilderEditorTestPrivate;
	const TArray<FWorldBuilderUnitEntry>& Units = M_Editor->GetCatalog()->Units;
	Check(not Units.IsEmpty(), TEXT("catalog_has_enemy_units"), FString::FromInt(Units.Num()));
	if (Units.IsEmpty())
	{
		return;
	}
	// A map of its own; the skirmish map stays as it was saved.
	M_Editor->GetMutableDocument()->Header.Id = FGuid::NewGuid();
	M_Editor->GetMutableDocument()->Header.Name = TestMissionName;
	M_Editor->SetMapType(EWorldBuilderMapType::Mission);
	Place(TEXT("enemy_barracks"), BuildingPlace);
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	const int32 Gather = PlacePoint(TEXT("Gathering place"), GatherPlace);
	const int32 Village = PlacePoint(TEXT("Village"), VillagePlace);
	const int32 Landing = PlacePoint(TEXT("Landing zone"), LandingPlace);
	const int32 Bridge = PlacePoint(TEXT("Bridge"), BridgePlace);
	Check(M_Editor->GetDocument()->Mission.Points.Num() == 4, TEXT("place_points"));
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->ApplySettings();
	Mission.PlaceGroupAtPoint(EWorldBuilderGroupType::AttackWave, Gather);
	// The next click belongs to the route, and this one lands close enough to the point to use it.
	const FVector2D NearVillage = VillagePlace + FVector2D(300.0, -200.0);
	Stroke(NearVillage, NearVillage);
	const FWorldBuilderGroup* const Wave = Mission.GetSelectedGroup();
	Check(Wave && Wave->PointKey == Gather && Wave->Route.Num() == 1 && Wave->Route[0].PointKey == Village
	      && Wave->Route[0].Position == VillagePlace, TEXT("wave_uses_points"));
	Mission.EditSelectedGroup(FText::GetEmpty(), [](FWorldBuilderGroup& Group)
	{
		// Both waves come before the mission test looks for them.
		Group.FirstMinutes = 0.f;
		Group.Repeats = 2;
		Group.IntervalMinutes = WorldBuilderMissionLimits::MinIntervalMinutes;
	});
	PlaceGroup(EWorldBuilderGroupType::AirDrop, LandingPlace + FVector2D(0.0, 250.0));
	Check(Mission.GetSelectedGroup() && Mission.GetSelectedGroup()->PointKey == Landing, TEXT("placing_snaps_to_a_point"));
	Mission.EditSelectedGroup(FText::GetEmpty(), [](FWorldBuilderGroup& Group) { Group.FirstMinutes = 0.5f; });
	Mission.PlaceGroupAtPoint(EWorldBuilderGroupType::Patrol, Bridge);
	Mission.AddStopAtPoint(Landing);
	Check(Mission.GetSelectedGroup() && Mission.GetSelectedGroup()->Route.Num() == 2, TEXT("patrol_uses_points"));
	const int32 Guard = PlaceGroup(EWorldBuilderGroupType::Guard, GuardPlace);
	Mission.EditSelectedGroup(FText::GetEmpty(), [&Units](FWorldBuilderGroup& Group)
	{
		Group.Units = {{Units[0].Id, 2}, {Units.Last().Id, 1}};
	});
	const TArray<FWorldBuilderGroup>& Groups = M_Editor->GetDocument()->Mission.Groups;
	Check(Groups.Num() == static_cast<int32>(EWorldBuilderGroupType::Count), TEXT("place_forces"), FString::FromInt(Groups.Num()));
	Check(Groups.Num() > 0 && Groups[0].Route.Num() == 1, TEXT("route_point"));
	const FWorldBuilderMission Before = M_Editor->GetDocument()->Mission;
	M_Editor->DeleteSelection();
	Check(not M_Editor->GetDocument()->Mission.FindGroup(Guard), TEXT("delete_force"));
	M_Editor->Undo();
	Check(M_Editor->GetDocument()->Mission == Before, TEXT("undo_delete_force"));
	Stroke(GuardPlace, GuardPlace);
	Check(Mission.GetSelectedKey() == Guard, TEXT("click_selects_force"));
}

void UWorldBuilderEditorTestSubsystem::StepPoints()
{
	using namespace WorldBuilderEditorTestPrivate;
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Now;
	const auto GetWave = [&Now]() -> const FWorldBuilderGroup& { return Now.Groups[0]; };
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	Stroke(GatherPlace, GatherPlace);
	Check(Now == Before && M_Editor->GetMission().GetSelectedPointKey() == GetWave().PointKey, TEXT("click_selects_point"));
	const FVector2D NewPlace = GatherPlace + FVector2D(2000.0, 1000.0);
	Stroke(GatherPlace, NewPlace);
	Check(GetWave().Position.Equals(NewPlace, 1.0), TEXT("force_follows_its_point"), GetWave().Position.ToString());
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_move_point"));
	Stroke(GatherPlace, GatherPlace);
	M_Editor->DeleteSelection();
	Check(Now.Points.Num() == 3 && GetWave().PointKey == INDEX_NONE && GetWave().Position == GatherPlace,
	      TEXT("force_stays_when_its_point_goes"));
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_delete_point"));
	Stroke(GatherPlace, GatherPlace);
	LookAt(GatherPlace);
}

void UWorldBuilderEditorTestSubsystem::StepRoutePanel()
{
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->ApplySettings();
	M_Editor->GetMission().SelectGroup(M_Editor->GetDocument()->Mission.Groups[0].Key);
	M_Widget->TogglePlaceList(0);
	LookAt(WorldBuilderEditorTestPrivate::VillagePlace);
}

void UWorldBuilderEditorTestSubsystem::StepMirrorForces()
{
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Now;
	FWorldBuilderMirrorOptions Options = M_Editor->GetMirrorOptions();
	Check(not Options.bStarts && not Options.bForces, TEXT("mission_mirror_keeps_starts_and_forces"));
	Options.bForces = true;
	Options.Side = EWorldBuilderMirrorSide::North;
	Options.Way = EWorldBuilderMirrorWay::Flip;
	M_Editor->SetMirrorOptions(Options);
	Check(M_Editor->Mirror().IsEmpty(), TEXT("mirror_forces"));
	int32 Followers = 0;
	bool bAllFollow = true;
	for (FWorldBuilderGroup Group : Now.Groups)
	{
		Group.ForEachPlace([&](const FVector2D& Position, const int32 PointKey)
		{
			const FWorldBuilderPoint* const Point = Now.FindPoint(PointKey);
			Followers += Point ? 1 : 0;
			bAllFollow &= PointKey == INDEX_NONE || (Point && Point->Position == Position);
		});
	}
	// Village and landing zone lie on the seam, so only the other two points and three forces get a copy.
	Check(bAllFollow && Now.Points.Num() == 6 && Now.Groups.Num() == 7 && Followers == 11, TEXT("mirrored_forces_use_mirrored_points"),
	      FString::Printf(TEXT("%d points, %d forces, %d places"), Now.Points.Num(), Now.Groups.Num(), Followers));
	const FWorldBuilderMission Mirrored = Now;
	Check(not M_Editor->Mirror().IsEmpty() && Now == Mirrored, TEXT("mirror_forces_twice_changes_nothing"));
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_mirror_forces"));
	M_Widget->OpenMirrorDialog();
}

void UWorldBuilderEditorTestSubsystem::StepRegions()
{
	using namespace WorldBuilderEditorTestPrivate;
	Place(TEXT("enemy_barracks"), ProtectedPlace);
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->ApplySettings();
	PlaceGroup(EWorldBuilderGroupType::Guard, ReservePlace);
	Mission.EditSelectedGroup(FText::GetEmpty(), [](FWorldBuilderGroup& Group) { Group.MinDifficulty = ERTSGameDifficulty::Brutal; });
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Points;
	M_Editor->ApplySettings();
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	Mission.SetPlacedShape(EWorldBuilderRegionShape::Circle);
	const int32 Circle = PlacePoint(TEXT("Crossroads"), CirclePlace);
	Mission.SetPlacedShape(EWorldBuilderRegionShape::Box);
	const int32 Box = PlacePoint(TEXT("Depot"), BoxPlace);
	Mission.SetPlacedShape(EWorldBuilderRegionShape::None);
	Check(Now.FindRegion(Circle) && Now.FindRegion(Box) && Circle != Box, TEXT("place_regions"));
	const FWorldBuilderMission Before = Now;
	constexpr double PulledCm = 1000.0;
	const FVector2D EastEdge = BoxPlace + FVector2D(0.0, WorldBuilderMissionLimits::NewRegionCm);
	Stroke(EastEdge, EastEdge + FVector2D(0.0, PulledCm));
	const FVector2D Wanted(WorldBuilderMissionLimits::NewRegionCm, WorldBuilderMissionLimits::NewRegionCm + PulledCm);
	const FWorldBuilderPoint* const Region = Now.FindRegion(Box);
	Check(Region && Region->HalfSize.Equals(Wanted, 1.0) && Region->Position == BoxPlace, TEXT("pull_edge_of_region"),
	      Region ? Region->HalfSize.ToString() : FString());
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_pull_edge"));
	Stroke(EastEdge, EastEdge + FVector2D(0.0, PulledCm));
	LookAt(BoxPlace);
}

void UWorldBuilderEditorTestSubsystem::StepOtherObjectives()
{
	using namespace WorldBuilderEditorTestPrivate;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const TArray<FWorldBuilderObjective>& Objectives = M_Editor->GetDocument()->Mission.Objectives;
	const auto GetIssues = [this]
	{
		return WorldBuilderValidation::Check(*M_Editor->GetDocument(), *M_Editor->GetTerrain(), *M_Editor->GetCatalog(),
		                                     [this](const FName Id) { return M_Editor->GetObjectRadius(Id); });
	};
	const auto Add = [&Mission](const EWorldBuilderObjectiveKind Kind)
	{
		Mission.AddObjective();
		Mission.SetObjectiveKind(Kind);
	};
	constexpr bool bIsFinal = true;
	Add(EWorldBuilderObjectiveKind::Destroy);
	Stroke(ReservePlace, ReservePlace);
	Check(Objectives.Last().Targets.Num() == 1 && GetHasError(GetIssues()), TEXT("target_that_can_stay_away_is_refused"));
	Mission.RemoveObjective(Objectives.Num() - 1);
	Add(EWorldBuilderObjectiveKind::Survive);
	Mission.SetObjectiveMinutes(WorldBuilderMissionLimits::MinObjectiveMinutes, bIsFinal);
	Add(EWorldBuilderObjectiveKind::Protect);
	Stroke(GuardPlace, GuardPlace);
	Check(Objectives.Last().Targets.IsEmpty(), TEXT("protect_takes_no_forces"));
	Stroke(ProtectedPlace, ProtectedPlace);
	Check(Objectives.Last().Targets.Num() == 1, TEXT("protect_takes_buildings"));
	Add(EWorldBuilderObjectiveKind::Reach);
	Stroke(BoxPlace, BoxPlace);
	const FWorldBuilderPoint* const Reached = M_Editor->GetDocument()->Mission.FindRegion(Objectives.Last().PointKey);
	Check(Reached && Reached->Shape == EWorldBuilderRegionShape::Box, TEXT("click_chooses_region"));
	Add(EWorldBuilderObjectiveKind::Hold);
	Stroke(CirclePlace, CirclePlace);
	Mission.SetObjectiveMinutes(WorldBuilderMissionLimits::MinObjectiveMinutes, bIsFinal);
	const TArray<FWorldBuilderIssue> Issues = GetIssues();
	Check(Objectives.Num() == 6 && not GetHasError(Issues), TEXT("mission_with_every_kind_can_play"),
	      Issues.IsEmpty() ? FString() : Issues[0].Text.ToString());
	const FWorldBuilderMission Before = M_Editor->GetDocument()->Mission;
	Mission.SelectPoint(Objectives.Last().PointKey);
	Mission.DeleteSelectedPoint();
	Check(Objectives.Last().PointKey == INDEX_NONE && GetHasError(GetIssues()), TEXT("objective_without_region_is_refused"));
	M_Editor->Undo();
	Check(M_Editor->GetDocument()->Mission == Before, TEXT("undo_delete_region"));
	LookAt(CirclePlace);
}

void UWorldBuilderEditorTestSubsystem::StepTriggers()
{
	using namespace WorldBuilderEditorTestPrivate;
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const TArray<FWorldBuilderTrigger>& Triggers = M_Editor->GetDocument()->Mission.Triggers;
	// The order in which the steps before this one made the objectives.
	constexpr int32 Survive = 2;
	constexpr int32 Reach = 4;
	constexpr int32 Hold = 5;
	const int32 Depot = M_Editor->GetDocument()->Mission.Objectives[Reach].PointKey;
	Mission.AddTrigger();
	Check(Triggers.Num() == 1 && GetHasError(ListIssues(*M_Editor)), TEXT("trigger_without_result_is_refused"));
	Mission.EditTrigger(FText::GetEmpty(), [Depot](FWorldBuilderTrigger& Trigger)
	{
		Trigger.Minutes = 0.f;
		Trigger.Message = TEXT("Hold the line until the relief arrives.");
		Trigger.Radixite = 300;
		Trigger.RevealedKey = Depot;
	});
	Stroke(LandingPlace, LandingPlace);
	Check(Triggers[0].Forces.Num() == 1, TEXT("click_chooses_force_of_trigger"));
	Mission.AddTrigger();
	Mission.SetTriggerCause(EWorldBuilderTriggerCause::ObjectiveDone);
	Mission.EditTrigger(FText::GetEmpty(), [](FWorldBuilderTrigger& Trigger)
	{
		Trigger.Objective = Survive;
		Trigger.StartedObjective = Reach;
	});
	Mission.AddTrigger();
	Mission.SetTriggerCause(EWorldBuilderTriggerCause::Destroyed);
	Stroke(BuildingPlace, BuildingPlace);
	Mission.EditTrigger(FText::GetEmpty(), [](FWorldBuilderTrigger& Trigger)
	{
		Trigger.StartedObjective = Hold;
		Trigger.Message = TEXT("Their barracks is gone. Take the crossroads.");
		Trigger.Speaker = ERTSPortraitTypes::GermanTigerLoader;
	});
	Check(M_Editor->GetDocument()->FindObject(Triggers[2].TargetKey) != nullptr, TEXT("click_chooses_target_of_trigger"));
	Mission.AddTrigger();
	Mission.SetTriggerCause(EWorldBuilderTriggerCause::EnterRegion);
	Stroke(BoxPlace, BoxPlace);
	Mission.EditTrigger(FText::GetEmpty(), [](FWorldBuilderTrigger& Trigger) { Trigger.Metal = 200; });
	Check(Triggers[3].PointKey == Depot, TEXT("click_chooses_region_of_trigger"));
	const TArray<FWorldBuilderIssue> Issues = ListIssues(*M_Editor);
	Check(Triggers.Num() == 4 && not GetHasError(Issues), TEXT("mission_with_triggers_can_play"),
	      Issues.IsEmpty() ? FString() : Issues[0].Text.ToString());
	Mission.SelectTrigger(0);
	LookAt(LandingPlace);
}

void UWorldBuilderEditorTestSubsystem::StepTriggerRules()
{
	using namespace WorldBuilderEditorTestPrivate;
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const FWorldBuilderMission& Now = M_Editor->GetDocument()->Mission;
	const FWorldBuilderMission Before = Now;
	Mission.SelectTrigger(1);
	Mission.EditTrigger(FText::GetEmpty(), [](FWorldBuilderTrigger& Trigger) { Trigger.Objective = Trigger.StartedObjective; });
	Check(GetHasError(ListIssues(*M_Editor)), TEXT("trigger_that_waits_for_itself_is_refused"));
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_edit_trigger"));
	Mission.RemoveObjective(0);
	Check(Now.Triggers[1].Objective == Before.Triggers[1].Objective - 1
	      && Now.Triggers[2].StartedObjective == Before.Triggers[2].StartedObjective - 1, TEXT("triggers_keep_their_objectives"));
	M_Editor->Undo();
	Mission.RemoveTrigger(0);
	Check(Now.Triggers.Num() == Before.Triggers.Num() - 1, TEXT("remove_trigger"));
	M_Editor->Undo();
	Check(Now == Before, TEXT("undo_remove_trigger"));
}

void UWorldBuilderEditorTestSubsystem::StepPlayerRules()
{
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Map;
	M_Editor->ApplySettings();
	M_Editor->GetMission().Edit(FText::GetEmpty(), [](FWorldBuilderMission& Mission)
	{
		Mission.PlayerRules.bSetsResources = true;
		Mission.PlayerRules.Radixite = 1500;
		Mission.PlayerRules.Metal = 700;
		Mission.PlayerRules.VehicleParts = 300;
		Mission.PlayerRules.SetIsBlocked(EWorldBuilderUnitKind::HeavyTanks, true);
	});
	Check(M_Editor->GetDocument()->Mission.PlayerRules.BlockedKinds != 0, TEXT("player_settings"));
}

void UWorldBuilderEditorTestSubsystem::StepMissionObjectives()
{
	using namespace WorldBuilderEditorTestPrivate;
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
	M_Editor->ApplySettings();
	FWorldBuilderMissionEditor& Mission = M_Editor->GetMission();
	const auto GetIssues = [this]
	{
		return WorldBuilderValidation::Check(*M_Editor->GetDocument(), *M_Editor->GetTerrain(), *M_Editor->GetCatalog(),
		                                     [this](const FName Id) { return M_Editor->GetObjectRadius(Id); });
	};
	Check(GetHasError(GetIssues()), TEXT("mission_without_objectives_is_refused"));
	Mission.AddObjective();
	Stroke(GuardPlace, GuardPlace);
	Mission.AddObjective();
	Stroke(BuildingPlace, BuildingPlace);
	const TArray<FWorldBuilderObjective>& Objectives = M_Editor->GetDocument()->Mission.Objectives;
	const bool bHasTargets = Objectives.Num() == 2 && Objectives[0].Targets.Num() == 1 && Objectives[1].Targets.Num() == 1;
	Check(bHasTargets, TEXT("click_adds_targets"));
	const TArray<FWorldBuilderIssue> Issues = GetIssues();
	Check(not GetHasError(Issues), TEXT("mission_can_play"), Issues.IsEmpty() ? FString() : Issues[0].Text.ToString());
}

void UWorldBuilderEditorTestSubsystem::StepMissionEnemyAI()
{
	M_Editor->GetSettings().Tool = EWorldBuilderTool::EnemyAI;
	M_Editor->ApplySettings();
	M_Editor->GetMission().Edit(FText::GetEmpty(), [](FWorldBuilderMission& Mission)
	{
		Mission.EnemyAI.bHasBase = true;
		Mission.EnemyAI.Personality = ESkirmishPersonality::Aggressive;
		Mission.EnemyAI.BuildFocus = ESkirmishBuildFocus::TankLover;
		Mission.EnemyAI.QuietMinutes = 1.f;
		Mission.EnemyAI.EconomySpeed = 1.5f;
		Mission.EnemyAI.ArmyLimit = 20;
	});
	Check(M_Editor->GetDocument()->Mission.EnemyAI.bHasBase, TEXT("enemy_ai"));
}

void UWorldBuilderEditorTestSubsystem::StepSaveMission()
{
	DeleteMapsNamed(WorldBuilderEditorTestPrivate::TestMissionName);
	Check(M_Widget->Save(), TEXT("save_mission"));
	const FWorldBuilderDocument& Saved = *M_Editor->GetDocument();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = WorldBuilderMapLibrary::LoadById(Saved.Header.Id, Error);
	Check(Loaded.IsValid() && Loaded->Header.bIsPlayable, TEXT("load_mission"), Error.ToString());
	const bool bIsSameMission = Loaded.IsValid() && Loaded->Header.Type == EWorldBuilderMapType::Mission
		&& Loaded->Mission == WorldBuilderEditorTestPrivate::AsSaved(Saved);
	Check(bIsSameMission, TEXT("load_mission_content"));
}

void UWorldBuilderEditorTestSubsystem::StepBuildCoopMap()
{
	using namespace WorldBuilderEditorTestPrivate;
	FWorldBuilderDocument& Document = *M_Editor->GetMutableDocument();
	Document.Header.Id = FGuid::NewGuid();
	Document.Header.Name = TestCoopName;
	Document.Header.Starts = {{FVector2D(-22000.0, 0.0), 0.f}, {FVector2D(22000.0, 0.0), 180.f}, {FVector2D(0.0, 24000.0), 270.f}};
	M_Editor->SetMapType(EWorldBuilderMapType::Coop);
	M_Editor->GetMission().Edit(FText::GetEmpty(), [](FWorldBuilderMission& Mission)
	{
		Mission.Groups.Reset();
		Mission.Points.Reset();
		Mission.Objectives.Reset();
		Mission.Triggers.Reset();
		Mission.EnemyAI.bHasBase = false;
		Mission.PlayerRules.Radixite = 2000;
	});
	const auto GetIssues = [this]
	{
		return WorldBuilderValidation::Check(*M_Editor->GetDocument(), *M_Editor->GetTerrain(), *M_Editor->GetCatalog(),
		                                     [this](const FName Id) { return M_Editor->GetObjectRadius(Id); });
	};
	Check(GetHasError(GetIssues()), TEXT("coop_without_crystals_is_refused"));
	for (const double X : {-18000.0, 18000.0})
	{
		Place(TEXT("radixite_crystal_large"), FVector2D(X, 5000.0));
		Place(TEXT("radixite_crystal_large"), FVector2D(X, -5000.0));
	}
	Place(TEXT("garrison_bunker_1"), FVector2D(-6000.0, 6000.0), 90.f);
	Place(TEXT("wheat_field"), FVector2D(-12000.0, -12000.0));
	Place(TEXT("enemy_barracks"), BuildingPlace);
	Place(TEXT("enemy_barracks"), ProtectedPlace);
	StepMissionEnemyAI();
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Enemy;
	M_Editor->ApplySettings();
	const int32 Guard = PlaceGroup(EWorldBuilderGroupType::Guard, GuardPlace);
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Objectives;
	M_Editor->ApplySettings();
	M_Editor->GetMission().AddObjective();
	Stroke(GuardPlace, GuardPlace);
	Stroke(BuildingPlace, BuildingPlace);
	M_Editor->GetMission().AddObjective();
	M_Editor->GetMission().SetObjectiveKind(EWorldBuilderObjectiveKind::Survive);
	constexpr bool bIsFinal = true;
	M_Editor->GetMission().SetObjectiveMinutes(WorldBuilderMissionLimits::MinObjectiveMinutes, bIsFinal);
	M_Editor->GetMission().AddObjective();
	M_Editor->GetMission().SetObjectiveKind(EWorldBuilderObjectiveKind::Protect);
	Stroke(ProtectedPlace, ProtectedPlace);
	M_Editor->GetSettings().Tool = EWorldBuilderTool::Triggers;
	M_Editor->ApplySettings();
	M_Editor->GetMission().AddTrigger();
	M_Editor->GetMission().EditTrigger(FText::GetEmpty(), [](FWorldBuilderTrigger& Trigger)
	{
		constexpr int32 Survive = 1;
		Trigger.Minutes = 0.f;
		Trigger.Message = TEXT("Stand together until the relief arrives.");
		Trigger.Radixite = 200;
		Trigger.StartedObjective = Survive;
	});
	M_Editor->GetMission().AddTrigger();
	M_Editor->GetMission().SetTriggerCause(EWorldBuilderTriggerCause::Destroyed);
	Stroke(BuildingPlace, BuildingPlace);
	M_Editor->GetMission().EditTrigger(FText::GetEmpty(), [](FWorldBuilderTrigger& Trigger) { Trigger.Message = TEXT("Well done."); });
	const TArray<FWorldBuilderIssue> Issues = GetIssues();
	Check(Guard != INDEX_NONE && not GetHasError(Issues), TEXT("coop_can_play"),
	      Issues.IsEmpty() ? FString() : Issues[0].Text.ToString());
}

void UWorldBuilderEditorTestSubsystem::StepBuildSkirmishMap()
{
	using namespace WorldBuilderEditorTestPrivate;
	FWorldBuilderDocument& Document = *M_Editor->GetMutableDocument();
	Document.Header.Id = FGuid::NewGuid();
	Document.Header.Name = TestSkirmishName;
	Document.Header.Starts = {
		{FVector2D(-20000.0, -20000.0), 45.f}, {FVector2D(20000.0, 20000.0), 225.f},
		{FVector2D(-20000.0, 20000.0), 315.f}, {FVector2D(20000.0, -20000.0), 135.f}
	};
	M_Editor->SetMapType(EWorldBuilderMapType::Skirmish);
	M_Editor->GetMission().Edit(FText::GetEmpty(), [](FWorldBuilderMission& Mission) { Mission = FWorldBuilderMission(); });
	Check(not WorldBuilderValidation::GetIsFitForLan(Document), TEXT("skirmish_without_crystals_is_not_for_two"));
	constexpr double TowardsMiddleCm = 6000.0;
	for (const FWorldBuilderStart& Start : TArray<FWorldBuilderStart>(Document.Header.Starts))
	{
		const FVector2D Inwards = -Start.Position.GetSignVector() * TowardsMiddleCm;
		Place(TEXT("radixite_crystal_large"), Start.Position + FVector2D(Inwards.X, 0.0));
		Place(TEXT("radixite_crystal_large"), Start.Position + FVector2D(0.0, Inwards.Y));
	}
	Place(TEXT("garrison_bunker_1"), FVector2D(0.0, 6000.0), 90.f);
	Place(TEXT("wheat_field"), FVector2D(0.0, -6000.0));
	Check(WorldBuilderValidation::GetIsFitForLan(Document), TEXT("skirmish_is_for_two"));
}

void UWorldBuilderEditorTestSubsystem::StepSaveSkirmishMap()
{
	using namespace WorldBuilderEditorTestPrivate;
	DeleteMapsNamed(TestSkirmishName);
	Check(M_Widget->Save(), TEXT("save_skirmish"));
	const TArray<FRTSCoopCustomMap> Maps = FRTSCoopCustomMapSource::GetMaps();
	const FRTSCoopCustomMap* const Listed = Maps.FindByPredicate([](const FRTSCoopCustomMap& Map)
	{
		return Map.Name == TestSkirmishName;
	});
	constexpr int32 FourStarts = 4;
	Check(Listed && Listed->Legal() && Listed->bIsSkirmish && Listed->StartCount == FourStarts && Listed->GetIsInstalled(),
	      TEXT("lobby_lists_the_skirmish"), FString::FromInt(Maps.Num()));
	const TArray<FVector2D> Places = Listed ? FRTSCoopCustomMapSource::Get().ListStarts(*Listed) : TArray<FVector2D>();
	Check(Places.Num() == FourStarts && Places[0].X < 0.5 && Places[0].Y > 0.5, TEXT("lobby_marks_the_starts"),
	      Places.IsEmpty() ? FString() : Places[0].ToString());
}

void UWorldBuilderEditorTestSubsystem::StepSaveCoopMap()
{
	DeleteMapsNamed(WorldBuilderEditorTestPrivate::TestCoopName);
	Check(M_Widget->Save(), TEXT("save_coop"));
	const TArray<FRTSCoopCustomMap> Maps = FRTSCoopCustomMapSource::GetMaps();
	const FRTSCoopCustomMap* const Listed = Maps.FindByPredicate([](const FRTSCoopCustomMap& Map)
	{
		return Map.Name == WorldBuilderEditorTestPrivate::TestCoopName;
	});
	Check(Listed && Listed->Legal() && Listed->GetIsInstalled(), TEXT("coop_lobby_lists_the_map"), FString::FromInt(Maps.Num()));
}

void UWorldBuilderEditorTestSubsystem::StepUnfairFiles()
{
	// Files that claim to have passed the map check but cannot be played.
	const auto GetIsPlayable = [](const FWorldBuilderDocument& Document)
	{
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document.ToBytes(), Error);
		return Loaded.IsValid() && Loaded->Header.bIsPlayable;
	};
	FWorldBuilderDocument Document = *M_Editor->GetDocument();
	Document.Header.bIsPlayable = true;
	Check(GetIsPlayable(Document), TEXT("fair_file_is_playable"));
	FWorldBuilderDocument Endless = Document;
	Endless.Header.Type = EWorldBuilderMapType::Mission;
	Endless.Mission.Objectives.Reset();
	Check(not GetIsPlayable(Endless), TEXT("mission_file_without_objectives"));
	Document.Header.Starts[0].Position.X = Document.Header.GetHalfExtentCm();
	Check(not GetIsPlayable(Document), TEXT("start_outside_the_map"));

	// The nearest pairs first would leave the second player a crystal at 240 m.
	const TArray<FVector2D> Crystals = {{-9000.0, 0.0}, {-10000.0, 0.0}, {6000.0, 0.0}, {16000.0, 0.0}};
	const TArray<FWorldBuilderStart> Starts = {{FVector2D::ZeroVector, 0.f}, {FVector2D(15000.0, 0.0), 0.f}};
	const TArray<int32> Shares = WorldBuilderCoopArrival::ShareCrystals(Crystals, Starts);
	const bool bIsFair = Shares.Num() == 4 && Shares[0] < 2 && Shares[1] < 2 && Shares[2] >= 2 && Shares[3] >= 2;
	Check(bIsFair, TEXT("crystals_are_shared_fairly"));
}

void UWorldBuilderEditorTestSubsystem::StepDamagedFiles()
{
	const TArray<uint8> Good = M_Editor->GetDocument()->ToBytes();
	FRandomStream Random(WorldBuilderEditorTestPrivate::FuzzSeed);
	constexpr int32 Rounds = 120;
	int32 Refused = 0;
	for (int32 Round = 0; Round < Rounds; ++Round)
	{
		TArray<uint8> Bad = Good;
		if (Round % 2 == 0)
		{
			Bad.SetNum(Random.RandRange(0, Good.Num() - 1));
		}
		else
		{
			// Most rounds hit the header, where the lengths are.
			constexpr int32 HeaderBytes = 200;
			Bad[Random.RandRange(0, FMath::Min(HeaderBytes, Good.Num() - 1))] = static_cast<uint8>(Random.RandRange(0, 255));
		}
		FText Error;
		FWorldBuilderMapHeader Header;
		FWorldBuilderDocument::ReadHeader(Bad, Header);
		Refused += FWorldBuilderDocument::FromBytes(Bad, Error).IsValid() ? 0 : 1;
	}
	StepUnfairFiles();
	Check(Refused >= Rounds / 2, TEXT("damaged_files_are_refused"), FString::Printf(TEXT("%d of %d, no crash"), Refused, Rounds));
}

#else

bool UWorldBuilderEditorTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UWorldBuilderEditorTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UWorldBuilderEditorTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWorldBuilderEditorTestSubsystem, STATGROUP_Tickables);
}

#endif
