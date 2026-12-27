// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack31PlayersPrivate
{
	using EMap = EWorldBuilderMapType;
	using EOwner = EWorldBuilderOwner;
	using EShape = EWorldBuilderRegionShape;

	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadsMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderFogSheets>, FogSheetsMember, UWorldBuilderEditor, M_FogSheets);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, CatalogMember, UWorldBuilderEditor, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, DocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), AddEditMember, UWorldBuilderEditor, AddEdit);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainScaleMember, UWorldBuilderTerrain, M_LandscapeScale);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainOriginMember, UWorldBuilderTerrain, M_Origin);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, StageCatalogMember, AWorldBuilderObjectStage, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, StageTerrainMember, AWorldBuilderObjectStage, M_Terrain);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double StartDistanceCm = 14000.0;
	const FVector2D South(-StartDistanceCm, 0.0);
	const FVector2D North(StartDistanceCm, 0.0);
	const FVector2D East(0.0, StartDistanceCm);
	const FName TankId(TEXT("attack31_players_tank"));

	struct FBench
	{
		const TSharedRef<FWorldBuilderDocument> Map;
		UWorldBuilderEditor& Editor;
		UWorldBuilderTerrain& Terrain;
		UWorldBuilderCatalog& Catalog;
		FWorldBuilderMissionEditor& Mission;

		explicit FBench(const EMap Type)
			: Map(FWorldBuilderDocument::MakeNew(TEXT("Attack 31 Players"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			, Editor(*NewObject<UWorldBuilderEditor>(GetTransientPackage()))
			, Terrain(*NewObject<UWorldBuilderTerrain>(GetTransientPackage()))
			, Catalog(*NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
			, Mission(Editor.GetMission())
		{
			constexpr int32 Quads = 32;
			constexpr int32 HalfQuads = Quads / 2;
			const double HalfExtent = Map->Header.GetHalfExtentCm();
			const double QuadCm = HalfExtent / HalfQuads;
			Map->Header.Type = Type;
			Terrain.GetMutableData().Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
			Terrain.*TerrainScaleMember = FVector(QuadCm, QuadCm, 1.0);
			Terrain.*TerrainOriginMember = FVector(-HalfExtent, -HalfExtent, 0.0);
			AWorldBuilderObjectStage& Stage = *NewObject<AWorldBuilderObjectStage>(GetTransientPackage());
			Stage.*StageCatalogMember = &Catalog;
			Stage.*StageTerrainMember = &Terrain;
			Editor.*TerrainMember = &Terrain;
			Editor.*StageMember = &Stage;
			Editor.*RoadsMember = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
			Editor.*FogSheetsMember = NewObject<AWorldBuilderFogSheets>(GetTransientPackage());
			Editor.*CatalogMember = &Catalog;
			Editor.*DocumentMember = Map.ToSharedPtr();
			Mission.Begin(*Map, Catalog, [this](FWorldBuilderEdit&& Edit)
			{
				constexpr bool bMayMirror = true;
				(Editor.*AddEditMember)(MoveTemp(Edit), bMayMirror);
			});
		}

		bool CanPlay() const
		{
			constexpr float FootRadiusCm = 300.f;
			const auto GetFoot = [](const FName) { return FWorldBuilderFoot(FootRadiusCm); };
			return WorldBuilderValidation::GetCanPlay(WorldBuilderValidation::Check(*Map, Terrain, Catalog, GetFoot));
		}

		void AddCatalogEntry(const FName Id, const EWorldBuilderCategory Category) const
		{
			FWorldBuilderCatalogEntry& Entry = Catalog.Entries.AddDefaulted_GetRef();
			Entry.Id = Id;
			Entry.Category = Category;
		}

		int32 AddObject(const FName Id, const FVector2D& Place, const EOwner Owner) const
		{
			FWorldBuilderObject Object;
			Object.CatalogId = Id;
			Object.Position = Place;
			Object.Owner = Owner;
			return Map->AddObject(Object);
		}

		int32 AddPoint(const FVector2D& Place, const EShape Shape, const TCHAR* const DisplayName) const
		{
			FWorldBuilderPoint& Point = Map->Mission.Points.AddDefaulted_GetRef();
			Point.Key = Map->TakeKey();
			Point.Name = DisplayName;
			Point.Position = Place;
			Point.Shape = Shape;
			Point.HalfSize = Point.GetIsRegion() ? FVector2D(WorldBuilderMissionLimits::NewRegionCm) : FVector2D::ZeroVector;
			return Point.Key;
		}

		int32 AddGuard(const FVector2D& Place) const
		{
			constexpr int32 OneTank = 1;
			FWorldBuilderGroup Group;
			Group.Type = EWorldBuilderGroupType::Guard;
			Group.Position = Place;
			Group.Units.Add({TankId, OneTank});
			return Map->AddGroup(Group);
		}

		TSharedPtr<FWorldBuilderDocument> Reopen() const
		{
			FWorldBuilderDocument Saved = Editor.CopyDocument();
			const int32 Quads = Saved.Header.ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
			Saved.Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
			FText Error;
			return FWorldBuilderDocument::FromBytes(Saved.ToBytes(), Error);
		}
	};

	FWorldBuilderMirrorOptions MakeForceMirror(const bool bClearRest)
	{
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EMap::Mission);
		Options.Way = EWorldBuilderMirrorWay::Flip;
		Options.Side = EWorldBuilderMirrorSide::South;
		Options.bClearRest = bClearRest;
		Options.bHeights = false;
		Options.bPaint = false;
		Options.bObjects = false;
		Options.bFog = false;
		Options.bLamps = false;
		Options.bForces = true;
		return Options;
	}

	void SelectStartAt(UWorldBuilderEditor& Editor, const FVector2D& Place)
	{
		Editor.GetSettings().Tool = EWorldBuilderTool::Starts;
		Editor.ApplySettings();
		FWorldBuilderPointer Pointer;
		Pointer.bIsOnGround = true;
		Pointer.bAlt = true;
		Pointer.Ground = FVector(Place, 0.0);
		Editor.PressPrimary(Pointer);
		Editor.ReleasePrimary(Pointer);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31PlayersUnusedStartHasNeutralMarkerTest,
	"RTS.WorldBuilder.Attack31.PlayersUnusedStartHasNeutralMarker", WorldBuilderAttack31PlayersPrivate::Flags)

bool FWorldBuilderAttack31PlayersUnusedStartHasNeutralMarkerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31PlayersPrivate;
	const FBench Bench(EMap::Mission);
	Bench.Map->Header.Starts = {{South}, {North}};
	constexpr int32 SecondStart = 1;
	const FLinearColor Neutral = WorldBuilderOwners::GetColor(EOwner::None);
	const FLinearColor Enemy = WorldBuilderOwners::GetColor(EOwner::Enemy);
	TestTrue(TEXT("The second start has neutral markers on the map and minimap while the enemy has no base"),
	         Bench.Editor.GetStartColor(SecondStart).Equals(Neutral));
	Bench.Mission.Edit(FText::FromString(TEXT("Enemy AI")), [](FWorldBuilderMission& Mission)
	{
		Mission.EnemyAI.bHasBase = true;
	});
	TestTrue(TEXT("Enabling the enemy base gives the start the enemy marker color"), Bench.Editor.GetStartColor(SecondStart).Equals(Enemy));
	Bench.Editor.Undo();
	TestTrue(TEXT("Undo returns the unused start to its neutral marker color"), Bench.Editor.GetStartColor(SecondStart).Equals(Neutral));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31PlayersUnspawnedTankDoesNotBlockArrivalTest,
	"RTS.WorldBuilder.Attack31.PlayersUnspawnedTankDoesNotBlockArrival", WorldBuilderAttack31PlayersPrivate::Flags)

bool FWorldBuilderAttack31PlayersUnspawnedTankDoesNotBlockArrivalTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31PlayersPrivate;
	const FBench Bench(EMap::Skirmish);
	Bench.Map->Header.Starts = {{South}, {North}, {East}};
	Bench.AddCatalogEntry(TankId, EWorldBuilderCategory::Tanks);
	const int32 Tank = Bench.AddObject(TankId, South, EOwner::Player3);
	TestFalse(TEXT("Check blocks play while the tank will appear where player 1 arrives"), Bench.CanPlay());
	SelectStartAt(Bench.Editor, East);
	Bench.Editor.DeleteSelection();
	const FWorldBuilderObject* const LeftOnMap = Bench.Map->FindObject(Tank);
	if (not TestTrue(TEXT("Removing start 3 leaves its tank in the editor with no start for its owner"),
	                 LeftOnMap && LeftOnMap->Owner == EOwner::Player3
	                     && Bench.Map->Header.Starts.Num() == Bench.Map->Header.GetMinStarts()))
	{
		return false;
	}
	TestTrue(TEXT("Check lets player 1 arrive when the tank will never appear"), Bench.CanPlay());
	Bench.Editor.Undo();
	TestFalse(TEXT("Undo makes the tank an obstacle at player 1's arrival again"), Bench.CanPlay());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31PlayersMirrorKeepsPointAndCopiesRegionTest,
	"RTS.WorldBuilder.Attack31.PlayersMirrorKeepsPointAndCopiesRegion", WorldBuilderAttack31PlayersPrivate::Flags)

bool FWorldBuilderAttack31PlayersMirrorKeepsPointAndCopiesRegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31PlayersPrivate;
	const FBench Bench(EMap::Mission);
	(void)Bench.AddPoint(South, EShape::Circle, TEXT("South crossing"));
	const int32 Rally = Bench.AddPoint(North, EShape::None, TEXT("Rally point"));
	constexpr bool bClearRest = false;
	Bench.Editor.ChooseMirrorOptions(MakeForceMirror(bClearRest));
	(void)Bench.Editor.Mirror();
	const FWorldBuilderMission& Mission = Bench.Map->Mission;
	const FWorldBuilderPoint* const RallyPoint = Mission.FindPoint(Rally);
	TestTrue(TEXT("With clearing off, the northern rally point still has its original key and stays a plain point"),
	         RallyPoint && RallyPoint->Position == North && not RallyPoint->GetIsRegion());
	const FWorldBuilderPoint* const CopiedRegion = Mission.FindRegionAt(North);
	TestTrue(TEXT("The southern crossing is copied as a separate region around the northern rally point"),
	         CopiedRegion && CopiedRegion->Position == North && CopiedRegion->Key != Rally);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31PlayersMergedGuardKeepsDestroyTargetTest,
	"RTS.WorldBuilder.Attack31.PlayersMergedGuardKeepsDestroyTarget", WorldBuilderAttack31PlayersPrivate::Flags)

bool FWorldBuilderAttack31PlayersMergedGuardKeepsDestroyTargetTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31PlayersPrivate;
	const FBench Bench(EMap::Mission);
	const int32 SouthGuard = Bench.AddGuard(South);
	const int32 NorthGuard = Bench.AddGuard(North);
	Bench.Mission.AddObjective();
	Bench.Mission.SetObjectiveKind(EWorldBuilderObjectiveKind::Destroy);
	Bench.Mission.PressObjective(North, nullptr);
	const FWorldBuilderMission& Mission = Bench.Map->Mission;
	if (not TestTrue(TEXT("The Destroy objective names the northern guard"), Mission.Objectives.Last().Targets.Contains(NorthGuard)))
	{
		return false;
	}
	constexpr bool bClearRest = true;
	constexpr bool bMirrorOn = true;
	Bench.Editor.ChooseMirrorOptions(MakeForceMirror(bClearRest));
	if (not TestTrue(TEXT("Mirroring while working is enabled for enemy forces"), Bench.Editor.SetIsMirrorOn(bMirrorOn).IsEmpty()))
	{
		return false;
	}
	Bench.Mission.PressEnemy(South);
	Bench.Mission.HoldEnemy(FVector2D::ZeroVector);
	Bench.Mission.ReleaseEnemy();
	const FWorldBuilderGroup* const GuardOnSeam = Mission.FindGroup(SouthGuard);
	TestTrue(TEXT("The guard on the seam represents both copies"),
	         GuardOnSeam && GuardOnSeam->Position.IsZero() && not Mission.FindGroup(NorthGuard));
	TestTrue(TEXT("The Destroy objective follows the merged guard to the seam"), Mission.Objectives.Last().Targets.Contains(SouthGuard));
	Bench.Editor.Undo();
	TestTrue(TEXT("Undo restores the northern guard and the objective names it again"),
	         Mission.FindGroup(NorthGuard) && Mission.Objectives.Last().Targets.Contains(NorthGuard));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31PlayersMergedPointKeepsSavedVariableTest,
	"RTS.WorldBuilder.Attack31.PlayersMergedPointKeepsSavedVariable", WorldBuilderAttack31PlayersPrivate::Flags)

bool FWorldBuilderAttack31PlayersMergedPointKeepsSavedVariableTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31PlayersPrivate;
	const FBench Bench(EMap::Mission);
	Bench.Map->Header.Starts = {{South}};
	const int32 SouthPoint = Bench.AddPoint(South, EShape::None, TEXT("South rally"));
	const int32 NorthPoint = Bench.AddPoint(North, EShape::None, TEXT("North rally"));
	FWorldBuilderTriggerEditor& Triggers = Bench.Mission.GetTriggers();
	if (not TestTrue(TEXT("A trigger can store a named place as a point variable"), Triggers.AddVariable(EWorldBuilderVariableType::Point)))
	{
		return false;
	}
	Triggers.SetVariableStartKey(NorthPoint);
	constexpr bool bClearRest = true;
	constexpr bool bMirrorOn = true;
	Bench.Editor.ChooseMirrorOptions(MakeForceMirror(bClearRest));
	if (not TestTrue(TEXT("Mirroring while working is enabled for rally points"), Bench.Editor.SetIsMirrorOn(bMirrorOn).IsEmpty()))
	{
		return false;
	}
	Bench.Mission.PressPoint(South);
	Bench.Mission.HoldPoint(FVector2D::ZeroVector);
	Bench.Mission.ReleasePoint();
	const FWorldBuilderMission& Mission = Bench.Map->Mission;
	TestTrue(TEXT("The point variable follows the surviving rally point after the two meet"),
	         not Mission.Variables.IsEmpty() && Mission.Variables.Last().StartKey == SouthPoint && not Mission.FindPoint(NorthPoint));
	const TSharedPtr<FWorldBuilderDocument> Reopened = Bench.Reopen();
	if (not TestTrue(TEXT("The mission with the merged rally point opens after saving"), Reopened.IsValid()))
	{
		return false;
	}
	const FWorldBuilderPoint* const SavedPoint = Reopened->Mission.FindPoint(SouthPoint);
	TestTrue(TEXT("The reopened variable points to the surviving rally point on the seam"),
	         SavedPoint && SavedPoint->Position.IsZero() && not Reopened->Mission.Variables.IsEmpty()
		         && Reopened->Mission.Variables.Last().StartKey == SouthPoint);
	Bench.Editor.Undo();
	TestTrue(TEXT("Undo restores the original rally point as the variable's starting value"),
	         Mission.FindPoint(NorthPoint) && not Mission.Variables.IsEmpty() && Mission.Variables.Last().StartKey == NorthPoint);
	return true;
}

#endif
