// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Coop/WorldBuilderCoopArrival.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack29PlayersPrivate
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
	const FVector2D Middle = FVector2D::ZeroVector;
	const FName TankId(TEXT("attack29_players_tank"));

	TSharedRef<FWorldBuilderDocument> MakeMap(const EMap Type)
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("Attack 29 Players"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = Type;
		return Map;
	}

	struct FBench
	{
		const TSharedRef<FWorldBuilderDocument> Map;
		UWorldBuilderEditor& Editor;
		UWorldBuilderTerrain& Terrain;
		UWorldBuilderCatalog& Catalog;
		FWorldBuilderMissionEditor& Mission;

		explicit FBench(const EMap Type)
			: Map(MakeMap(Type))
			, Editor(*NewObject<UWorldBuilderEditor>(GetTransientPackage()))
			, Terrain(*NewObject<UWorldBuilderTerrain>(GetTransientPackage()))
			, Catalog(*NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
			, Mission(Editor.GetMission())
		{
			constexpr int32 Quads = 32;
			constexpr int32 HalfQuads = Quads / 2;
			const double HalfExtent = Map->Header.GetHalfExtentCm();
			const double QuadCm = HalfExtent / HalfQuads;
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

		TArray<FWorldBuilderIssue> Check() const
		{
			constexpr float FootRadiusCm = 300.f;
			return WorldBuilderValidation::Check(*Map, Terrain, Catalog, [](const FName) { return FWorldBuilderFoot(FootRadiusCm); });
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

	int32 AddPoint(FWorldBuilderDocument& Map, const FVector2D& Place, const EShape Shape, const TCHAR* const DisplayName)
	{
		FWorldBuilderPoint& Point = Map.Mission.Points.AddDefaulted_GetRef();
		Point.Key = Map.TakeKey();
		Point.Name = DisplayName;
		Point.Position = Place;
		Point.Shape = Shape;
		Point.HalfSize = Point.GetIsRegion() ? FVector2D(WorldBuilderMissionLimits::NewRegionCm) : FVector2D::ZeroVector;
		return Point.Key;
	}

	int32 AddObject(FWorldBuilderDocument& Map, const FName Id, const FVector2D& Place, const EOwner Owner = EOwner::None)
	{
		FWorldBuilderObject Object;
		Object.CatalogId = Id;
		Object.Owner = Owner;
		Object.Position = Place;
		return Map.AddObject(Object);
	}

	void AddTankEntry(UWorldBuilderCatalog& Catalog)
	{
		FWorldBuilderCatalogEntry& Entry = Catalog.Entries.AddDefaulted_GetRef();
		Entry.Id = TankId;
		Entry.Category = EWorldBuilderCategory::Tanks;
	}

	FVector2D TankSlotPlace(const int32 Slot)
	{
		constexpr double TankSpacingCm = 450.0;
		constexpr int32 TanksPerRow = 10;
		return East + FVector2D(Slot / TanksPerRow * TankSpacingCm, Slot % TanksPerRow * TankSpacingCm);
	}

	void FillTankSlots(FWorldBuilderDocument& Map)
	{
		for (int32 Slot = 0; Slot < WorldBuilderOwnedObjects::MaxUnits; ++Slot)
		{
			(void)AddObject(Map, TankId, TankSlotPlace(Slot), EOwner::Player1);
		}
	}

	bool GetSpawnsAt(const FWorldBuilderDocument& Map, const UWorldBuilderCatalog& Catalog, const FVector2D& Place)
	{
		TMap<EOwner, int32> LeftOut;
		return WorldBuilderOwnedObjects::ListForMatch(Map, Catalog, LeftOut).ContainsByPredicate([&Map, &Place](const int32 Index)
		{
			return Map.Objects[Index].Position == Place;
		});
	}

	bool TurnOnPointMirror(UWorldBuilderEditor& Editor)
	{
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EMap::Mission);
		Options.Way = EWorldBuilderMirrorWay::Flip;
		Options.Side = EWorldBuilderMirrorSide::South;
		Options.bHeights = false;
		Options.bPaint = false;
		Options.bObjects = false;
		Options.bFog = false;
		Options.bLamps = false;
		Options.bForces = true;
		Options.bClearRest = true;
		constexpr bool bMirrorOn = true;
		Editor.ChooseMirrorOptions(Options);
		return Editor.SetIsMirrorOn(bMirrorOn).IsEmpty();
	}

	bool HasForceAtPoint(const FWorldBuilderMission& Mission, const int32 ForceKey, const int32 PointKey)
	{
		const FWorldBuilderGroup* const Force = Mission.FindGroup(ForceKey);
		return Mission.FindPoint(PointKey) && Force && Force->PointKey == PointKey;
	}

	bool HasImmediateHoldAdvice(const FBench& Bench)
	{
		constexpr int32 FirstObjectiveNumber = 1;
		const FText Expected = FText::Format(NSLOCTEXT("WorldBuilderValidation", "HeldByForce",
			"Units of the player stand inside the region of objective {0}, so its time runs from the start."), FirstObjectiveNumber);
		return Bench.Check().ContainsByPredicate([&Expected](const FWorldBuilderIssue& Issue)
		{
			return Issue.Text.EqualTo(Expected);
		});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29PlayersSeamResizeKeepsRallyPointTest,
	"RTS.WorldBuilder.Attack29.PlayersSeamResizeKeepsRallyPoint", WorldBuilderAttack29PlayersPrivate::Flags)

bool FWorldBuilderAttack29PlayersSeamResizeKeepsRallyPointTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29PlayersPrivate;
	const FBench Bench(EMap::Mission);
	const int32 RallyPoint = AddPoint(*Bench.Map, Middle, EShape::None, TEXT("Rally point"));
	const int32 RegionKey = AddPoint(*Bench.Map, Middle, EShape::Circle, TEXT("Crossing"));
	FWorldBuilderGroup Guard;
	Guard.Type = EWorldBuilderGroupType::Guard;
	Guard.Position = Middle;
	Guard.PointKey = RallyPoint;
	constexpr int32 OneTank = 1;
	Guard.Units.Add({TankId, OneTank});
	const int32 GuardKey = Bench.Map->AddGroup(Guard);
	if (not TestTrue(TEXT("Automatic mirroring is on for points and regions"), TurnOnPointMirror(Bench.Editor)))
	{
		return false;
	}
	const FWorldBuilderMission& Mission = Bench.Map->Mission;
	if (not TestTrue(TEXT("The guard follows its named rally point under the region"), HasForceAtPoint(Mission, GuardKey, RallyPoint)))
	{
		return false;
	}
	constexpr double LargerRadiusCm = WorldBuilderMissionLimits::NewRegionCm + 1200.0;
	constexpr bool bFinal = true;
	Bench.Mission.SelectPoint(RegionKey);
	Bench.Mission.SetSelectedSize(FVector2D(LargerRadiusCm), bFinal);
	TestTrue(TEXT("Making the region larger leaves the distinct rally point and its guard link alone"),
	         HasForceAtPoint(Mission, GuardKey, RallyPoint));
	Bench.Editor.Undo();
	TestTrue(TEXT("Undo leaves the guard linked to its rally point"), HasForceAtPoint(Mission, GuardKey, RallyPoint));
	Bench.Editor.Redo();
	TestTrue(TEXT("Redo leaves the guard linked to its rally point"), HasForceAtPoint(Mission, GuardKey, RallyPoint));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29PlayersMergedRegionKeepsObjectiveTest,
	"RTS.WorldBuilder.Attack29.PlayersMergedRegionKeepsObjective", WorldBuilderAttack29PlayersPrivate::Flags)

bool FWorldBuilderAttack29PlayersMergedRegionKeepsObjectiveTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29PlayersPrivate;
	const FBench Bench(EMap::Mission);
	(void)AddPoint(*Bench.Map, South, EShape::Circle, TEXT("South crossing"));
	const int32 NorthRegion = AddPoint(*Bench.Map, North, EShape::Circle, TEXT("North crossing"));
	Bench.Mission.AddObjective();
	Bench.Mission.SetObjectiveKind(EWorldBuilderObjectiveKind::Reach);
	Bench.Mission.SetObjectiveRegion(NorthRegion);
	if (not TestTrue(TEXT("Automatic mirroring is on for the two crossing regions"), TurnOnPointMirror(Bench.Editor)))
	{
		return false;
	}
	Bench.Mission.PressPoint(South);
	Bench.Mission.HoldPoint(Middle);
	Bench.Mission.ReleasePoint();
	const FWorldBuilderMission& Mission = Bench.Map->Mission;
	const FWorldBuilderPoint* const Target = Mission.FindRegion(Mission.Objectives.Last().PointKey);
	TestTrue(TEXT("The Reach objective follows the crossing when the two regions meet on the mirror line"),
	         Target && Target->Position == Middle);
	Bench.Editor.Undo();
	TestEqual(TEXT("Undo restores the objective's link to the original northern crossing"), Mission.Objectives.Last().PointKey, NorthRegion);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29PlayersDormantObjectiveDoesNotChooseUnitsTest,
	"RTS.WorldBuilder.Attack29.PlayersDormantObjectiveDoesNotChooseUnits", WorldBuilderAttack29PlayersPrivate::Flags)

bool FWorldBuilderAttack29PlayersDormantObjectiveDoesNotChooseUnitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29PlayersPrivate;
	const FBench Bench(EMap::Mission);
	Bench.Map->Header.Starts = {{South}, {North}};
	AddTankEntry(Bench.Catalog);
	FillTankSlots(*Bench.Map);
	const int32 Convoy = AddObject(*Bench.Map, TankId, Middle, EOwner::Player1);
	Bench.Mission.AddObjective();
	Bench.Mission.SetObjectiveKind(EWorldBuilderObjectiveKind::Protect);
	Bench.Mission.PressObjective(Middle, Bench.Map->FindObject(Convoy));
	TestTrue(TEXT("The mission keeps room for the tank its Protect objective requires"), GetSpawnsAt(*Bench.Map, Bench.Catalog, Middle));
	Bench.Editor.SetMapType(EMap::Skirmish);
	if (not TestTrue(TEXT("The map is now a skirmish"), Bench.Map->Header.Type == EMap::Skirmish))
	{
		return false;
	}
	const TSharedPtr<FWorldBuilderDocument> Reopened = Bench.Reopen();
	if (not TestTrue(TEXT("The converted skirmish can be saved and reopened"), Reopened.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("Reopening retains the Protect objective for a later switch back to Mission"),
	         not Reopened->Mission.Objectives.IsEmpty() && not Reopened->Mission.Objectives.Last().Targets.IsEmpty());
	const FVector2D LastTank = TankSlotPlace(WorldBuilderOwnedObjects::MaxUnits - 1);
	TestTrue(TEXT("Skirmish brings the last tank of the original garrison within the cap"), GetSpawnsAt(*Reopened, Bench.Catalog, LastTank));
	TestFalse(TEXT("The extra tank cannot displace the skirmish garrison because of an inactive objective"),
	          GetSpawnsAt(*Reopened, Bench.Catalog, Middle));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29PlayersOmittedTankDoesNotHoldRegionTest,
	"RTS.WorldBuilder.Attack29.PlayersOmittedTankDoesNotHoldRegion", WorldBuilderAttack29PlayersPrivate::Flags)

bool FWorldBuilderAttack29PlayersOmittedTankDoesNotHoldRegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29PlayersPrivate;
	const FBench Bench(EMap::Mission);
	Bench.Map->Header.Starts = {{South}};
	AddTankEntry(Bench.Catalog);
	FillTankSlots(*Bench.Map);
	(void)AddObject(*Bench.Map, TankId, North, EOwner::Player1);
	const int32 Hill = AddPoint(*Bench.Map, North, EShape::Circle, TEXT("Hill"));
	Bench.Mission.AddObjective();
	Bench.Mission.SetObjectiveKind(EWorldBuilderObjectiveKind::Hold);
	Bench.Mission.SetObjectiveRegion(Hill);
	if (not TestFalse(TEXT("The extra tank on the hill is outside the match's placed-unit limit"),
	                  GetSpawnsAt(*Bench.Map, Bench.Catalog, North)))
	{
		return false;
	}
	TestFalse(TEXT("Check does not promise that the Hold timer runs at the start without a tank on the hill"), HasImmediateHoldAdvice(Bench));
	return true;
}

#endif
