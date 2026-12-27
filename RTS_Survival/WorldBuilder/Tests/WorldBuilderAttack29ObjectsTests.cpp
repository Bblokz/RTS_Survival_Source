// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectModel.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderPlacement.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack29ObjectsPrivate
{
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadsMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderFogSheets>, FogMember, UWorldBuilderEditor, M_FogSheets);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, CatalogMember, UWorldBuilderEditor, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, DocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainScaleMember, UWorldBuilderTerrain, M_LandscapeScale);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainOriginMember, UWorldBuilderTerrain, M_Origin);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, StageCatalogMember, AWorldBuilderObjectStage, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, StageTerrainMember, AWorldBuilderObjectStage, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderModelLibrary>, StageModelsMember, AWorldBuilderObjectStage, M_Models);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, RoadTerrainMember, AWorldBuilderRoadMeshes, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR((TMap<int32, FWorldBuilderObjectView>), ViewsMember, AWorldBuilderObjectStage, M_Views);
	UE_DEFINE_PRIVATE_MEMBER_PTR((TMap<FName, FWorldBuilderObjectModel>), CachedModelsMember, UWorldBuilderModelLibrary, M_Models);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 MapQuads = 32;
	constexpr float ModelHalfWidthCm = 400.f;
	constexpr double EyeHeightCm = 20000.0;
	constexpr double StartDistanceCm = 10000.0;
	const FVector2D South(-StartDistanceCm, 0.0);
	const FVector2D North = -South;
	const FName TankId(TEXT("Attack29_Tank"));
	const FName BuildingId(TEXT("Attack29_Outpost"));
	const FName PropId(TEXT("Attack29_Prop"));

	TSharedRef<FWorldBuilderDocument> MakeMap(const EWorldBuilderMapType Type)
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Attack 29 objects"), TEXT("Attack29_Land"), WorldBuilderLimits::SmallMapComponents);
		Document->Header.Type = Type;
		return Document;
	}

	int32 AddObject(FWorldBuilderDocument& Document, const FName Id, const FVector2D& Place, const EWorldBuilderOwner Owner)
	{
		FWorldBuilderObject Object;
		Object.CatalogId = Id;
		Object.Position = Place;
		Object.Owner = Owner;
		return Document.AddObject(Object);
	}

	FWorldBuilderPointer PointAt(const FVector2D& Place)
	{
		FWorldBuilderPointer Pointer;
		Pointer.bIsOnGround = true;
		Pointer.Ground = FVector(Place, 0.0);
		Pointer.RayStart = FVector(Place, EyeHeightCm);
		Pointer.RayDirection = FVector::DownVector;
		return Pointer;
	}

	bool HasIssue(const TArray<FWorldBuilderIssue>& Issues, const TCHAR* const Text)
	{
		return Issues.ContainsByPredicate([Text](const FWorldBuilderIssue& Issue)
		{
			return Issue.Text.ToString().Contains(Text, ESearchCase::CaseSensitive);
		});
	}

	bool IsInRoster(const FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const int32 Key)
	{
		TMap<EWorldBuilderOwner, int32> LeftOut;
		const TArray<int32> Roster = WorldBuilderOwnedObjects::ListForMatch(Document, Catalog, LeftOut);
		return Roster.ContainsByPredicate([&Document, Key](const int32 Index)
		{
			return Document.Objects[Index].Key == Key;
		});
	}

	/** The public tools with a flat terrain patch and cached bounds in place of a level and mesh assets. */
	struct FBuilder
	{
		const TSharedRef<FWorldBuilderDocument> Document;
		UWorldBuilderEditor& Editor = *NewObject<UWorldBuilderEditor>();
		UWorldBuilderTerrain& Terrain = *NewObject<UWorldBuilderTerrain>();
		AWorldBuilderObjectStage& Stage = *NewObject<AWorldBuilderObjectStage>();
		UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>();
		UWorldBuilderModelLibrary& Models = *NewObject<UWorldBuilderModelLibrary>();

		explicit FBuilder(const EWorldBuilderMapType Type, const double PatchQuadCm = 0.0)
			: Document(MakeMap(Type))
		{
			const double Half = PatchQuadCm > 0.0 ? PatchQuadCm * (MapQuads / 2) : Document->Header.GetHalfExtentCm();
			const double QuadCm = (Half + Half) / MapQuads;
			Terrain.GetMutableData().Initialise(FIntPoint(MapQuads, MapQuads), {});
			Terrain.*TerrainScaleMember = FVector(QuadCm, QuadCm, 1.0);
			Terrain.*TerrainOriginMember = FVector(-Half, -Half, 0.0);
			Stage.*StageCatalogMember = &Catalog;
			Stage.*StageTerrainMember = &Terrain;
			Stage.*StageModelsMember = &Models;
			Editor.*TerrainMember = &Terrain;
			Editor.*StageMember = &Stage;
			AWorldBuilderRoadMeshes* const Roads = NewObject<AWorldBuilderRoadMeshes>();
			Roads->*RoadTerrainMember = &Terrain;
			Editor.*RoadsMember = Roads;
			Editor.*FogMember = NewObject<AWorldBuilderFogSheets>();
			Editor.*CatalogMember = &Catalog;
			Editor.*DocumentMember = Document.ToSharedPtr();
			AddModel(PropId, EWorldBuilderCategory::Props);
			AddModel(BuildingId, EWorldBuilderCategory::EnemyBuildings);
			AddModel(TankId, EWorldBuilderCategory::Tanks);
		}

		void AddModel(const FName Id, const EWorldBuilderCategory Category, const bool bAlignToSlope = false)
		{
			FWorldBuilderCatalogEntry& Entry = Catalog.Entries.AddDefaulted_GetRef();
			Entry.Id = Id;
			Entry.Category = Category;
			Entry.DisplayName = FText::FromName(Id);
			Entry.bAlignToSlope = bAlignToSlope;
			constexpr double ModelHeightCm = 200.0;
			FWorldBuilderObjectModel Model;
			Model.Bounds = FBox(FVector(-ModelHalfWidthCm, -ModelHalfWidthCm, 0.0),
			                    FVector(ModelHalfWidthCm, ModelHalfWidthCm, ModelHeightCm));
			(Models.*CachedModelsMember).Add(Id, MoveTemp(Model));
		}

		int32 Put(const FName Id, const FVector2D& Place, const EWorldBuilderOwner Owner = EWorldBuilderOwner::None)
		{
			const int32 Key = AddObject(*Document, Id, Place, Owner);
			Stage.SyncObject(Key, Document->FindObject(Key));
			return Key;
		}

		void SelectTool(const EWorldBuilderTool Tool)
		{
			Editor.GetSettings().Tool = Tool;
			Editor.ApplySettings();
		}

		void Click(const FVector2D& Place)
		{
			const FWorldBuilderPointer Pointer = PointAt(Place);
			Editor.PressPrimary(Pointer);
			Editor.ReleasePrimary(Pointer);
		}

		TArray<FWorldBuilderIssue> Check() const
		{
			return WorldBuilderValidation::Check(*Document, Terrain, Catalog, [](const FName)
			{
				return FWorldBuilderFoot(ModelHalfWidthCm);
			});
		}
	};

	int32 AddTankBeyondOwnerLimit(FWorldBuilderDocument& Document, const EWorldBuilderOwner Owner)
	{
		constexpr double SpacingCm = 1000.0;
		constexpr int32 TanksPerRow = 10;
		for (int32 Index = 0; Index < WorldBuilderOwnedObjects::MaxUnits; ++Index)
		{
			const FVector2D Offset(Index / TanksPerRow * SpacingCm, Index % TanksPerRow * SpacingCm);
			AddObject(Document, TankId, South + Offset, Owner);
		}
		return AddObject(Document, TankId, North, Owner);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29ObjectsMissingOwnerOpensRouteTest,
	"RTS.WorldBuilder.Attack29.ObjectsMissingOwnerOpensRoute", WorldBuilderAttack29ObjectsPrivate::Flags)

bool FWorldBuilderAttack29ObjectsMissingOwnerOpensRouteTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29ObjectsPrivate;
	FBuilder Bench(EWorldBuilderMapType::Skirmish);
	const FVector2D ThirdStart(StartDistanceCm, StartDistanceCm);
	Bench.Document->Header.Starts = {{South}, {North}, {ThirdStart}};
	for (int32 Row = 0; Row <= MapQuads; ++Row)
	{
		const FVector2D Place(Bench.Terrain.VertexToWorld(FVector2D(MapQuads / 2, Row)));
		AddObject(*Bench.Document, BuildingId, Place, EWorldBuilderOwner::Player3);
	}
	constexpr const TCHAR* BlockedRoute = TEXT("Objects may block the way for tanks from start 1 to start 2");
	TestTrue(TEXT("Check sees the line of outposts between starts 1 and 2"), HasIssue(Bench.Check(), BlockedRoute));
	Bench.SelectTool(EWorldBuilderTool::Starts);
	Bench.Click(ThirdStart);
	Bench.Editor.DeleteSelection();
	constexpr int32 TwoStarts = 2;
	if (not TestEqual(TEXT("Deleting start 3 leaves just the two starts on either side"), Bench.Document->Header.Starts.Num(), TwoStarts))
	{
		return false;
	}
	TestFalse(TEXT("Check sees a clear route between starts 1 and 2 when the outposts cannot appear"), HasIssue(Bench.Check(), BlockedRoute));
	Bench.Editor.Undo();
	TestTrue(TEXT("Undo restores both start 3 and the obstruction for tanks"), HasIssue(Bench.Check(), BlockedRoute));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29ObjectsSculptTiltsNearbyPropTest,
	"RTS.WorldBuilder.Attack29.ObjectsSculptTiltsNearbyProp", WorldBuilderAttack29ObjectsPrivate::Flags)

bool FWorldBuilderAttack29ObjectsSculptTiltsNearbyPropTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29ObjectsPrivate;
	constexpr double QuadCm = 100.0;
	constexpr double PropOffsetCm = 125.0;
	FBuilder Bench(EWorldBuilderMapType::Skirmish, QuadCm);
	const FName SlopedProp(TEXT("Attack29_SlopeAlignedProp"));
	constexpr bool bAlignToSlope = true;
	Bench.AddModel(SlopedProp, EWorldBuilderCategory::Props, bAlignToSlope);
	const int32 Key = Bench.Put(SlopedProp, FVector2D(-PropOffsetCm, 0.0));
	const TMap<int32, FWorldBuilderObjectView>& Views = Bench.Stage.*ViewsMember;
	const FWorldBuilderObjectView* const Before = Views.Find(Key);
	if (not TestTrue(TEXT("The prop starts upright in the builder"), Before && Before->Transform.GetRotation().IsIdentity()))
	{
		return false;
	}
	Bench.SelectTool(EWorldBuilderTool::Sculpt);
	constexpr float SingleVertexBrushM = 1.f;
	constexpr float StrokeSeconds = 1.f;
	Bench.Editor.GetSettings().RadiusM = SingleVertexBrushM;
	Bench.Editor.GetSettings().SculptMode = EWorldBuilderSculptMode::Raise;
	const FWorldBuilderPointer Brush = PointAt(FVector2D::ZeroVector);
	Bench.Editor.PressPrimary(Brush);
	Bench.Editor.HoldPrimary(Brush, StrokeSeconds);
	Bench.Editor.ReleasePrimary(Brush);
	const FQuat MatchRotation = WorldBuilderPlacement::GetObjectTransform(Bench.Terrain, *Bench.Catalog.FindEntry(SlopedProp),
	                                                                      *Bench.Document->FindObject(Key)).GetRotation();
	TestFalse(TEXT("The prop follows the nearby rise when the match builds the map"), MatchRotation.IsIdentity());
	const FWorldBuilderObjectView* const Shown = Views.Find(Key);
	TestTrue(TEXT("The editor shows the same tilt as the match after sculpting the nearby ground"),
	         Shown && Shown->Transform.GetRotation().Equals(MatchRotation));
	Bench.Editor.Undo();
	const FWorldBuilderObjectView* const Restored = Views.Find(Key);
	TestTrue(TEXT("Undo returns the prop to its original upright pose"), Restored && Restored->Transform.GetRotation().IsIdentity());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29ObjectsOmittedTankDoesNotReachTest,
	"RTS.WorldBuilder.Attack29.ObjectsOmittedTankDoesNotReach", WorldBuilderAttack29ObjectsPrivate::Flags)

bool FWorldBuilderAttack29ObjectsOmittedTankDoesNotReachTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29ObjectsPrivate;
	const FBuilder Bench(EWorldBuilderMapType::Mission);
	Bench.Document->Header.Starts = {{South}};
	const int32 Extra = AddTankBeyondOwnerLimit(*Bench.Document, EWorldBuilderOwner::Player1);
	FWorldBuilderPoint& Region = Bench.Document->Mission.Points.AddDefaulted_GetRef();
	Region.Key = Bench.Document->TakeKey();
	Region.Name = TEXT("Far bank");
	Region.Position = North;
	Region.Shape = EWorldBuilderRegionShape::Circle;
	constexpr double RegionRadiusCm = 800.0;
	Region.HalfSize = FVector2D(RegionRadiusCm);
	FWorldBuilderObjective& Reach = Bench.Document->Mission.Objectives.AddDefaulted_GetRef();
	Reach.Kind = EWorldBuilderObjectiveKind::Reach;
	Reach.Title = TEXT("Reach the far bank");
	Reach.PointKey = Region.Key;
	TestFalse(TEXT("The match leaves out the only tank in the region because the owner is at the placement limit"),
	          IsInRoster(*Bench.Document, Bench.Catalog, Extra));
	constexpr const TCHAR* AlreadyReached = TEXT("so it is done at once");
	TestFalse(TEXT("Check does not say the objective completes at once when its only tank stays away"), HasIssue(Bench.Check(), AlreadyReached));
	const int32 FirstTank = Bench.Document->Objects[0].Key;
	Bench.Document->RemoveObject(FirstTank);
	TestTrue(TEXT("Check now sees that the tank which can appear will reach the objective at once"), HasIssue(Bench.Check(), AlreadyReached));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29ObjectsDormantObjectiveDoesNotPickSkirmishUnitsTest,
	"RTS.WorldBuilder.Attack29.ObjectsDormantObjectiveDoesNotPickSkirmishUnits", WorldBuilderAttack29ObjectsPrivate::Flags)

bool FWorldBuilderAttack29ObjectsDormantObjectiveDoesNotPickSkirmishUnitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29ObjectsPrivate;
	FBuilder Bench(EWorldBuilderMapType::Mission);
	const int32 Extra = AddTankBeyondOwnerLimit(*Bench.Document, EWorldBuilderOwner::Player1);
	FWorldBuilderObjective& Protect = Bench.Document->Mission.Objectives.AddDefaulted_GetRef();
	Protect.Kind = EWorldBuilderObjectiveKind::Protect;
	Protect.Title = TEXT("Protect the isolated tank");
	Protect.Targets = {Extra};
	TestTrue(TEXT("A mission gives the protected tank a place in the match"), IsInRoster(*Bench.Document, Bench.Catalog, Extra));
	Bench.Editor.SetMapType(EWorldBuilderMapType::Skirmish);
	Bench.Document->Header.Starts = {{South}, {North}};
	FWorldBuilderDocument WithoutObjective = *Bench.Document;
	WithoutObjective.Mission.Objectives.Reset();
	TMap<EWorldBuilderOwner, int32> LeftOutWithObjective;
	TMap<EWorldBuilderOwner, int32> LeftOutWithoutObjective;
	const TArray<int32> WithObjective = WorldBuilderOwnedObjects::ListForMatch(*Bench.Document, Bench.Catalog, LeftOutWithObjective);
	const TArray<int32> Without = WorldBuilderOwnedObjects::ListForMatch(WithoutObjective, Bench.Catalog, LeftOutWithoutObjective);
	TestTrue(TEXT("The skirmish brings the same tanks with or without the inactive objective"), WithObjective == Without);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack29ObjectsMirroredReplacementWarnsOfObjectiveTest,
	"RTS.WorldBuilder.Attack29.ObjectsMirroredReplacementWarnsOfObjective", WorldBuilderAttack29ObjectsPrivate::Flags)

bool FWorldBuilderAttack29ObjectsMirroredReplacementWarnsOfObjectiveTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack29ObjectsPrivate;
	FBuilder Bench(EWorldBuilderMapType::Mission);
	Bench.Put(BuildingId, South, EWorldBuilderOwner::Enemy);
	const int32 Twin = Bench.Put(BuildingId, North, EWorldBuilderOwner::Enemy);
	FWorldBuilderObjective& Target = Bench.Document->Mission.Objectives.AddDefaulted_GetRef();
	Target.Title = TEXT("Destroy the northern outpost");
	Target.Targets = {Twin};
	FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Mission);
	Options.bHeights = false;
	Options.bPaint = false;
	Bench.Editor.ChooseMirrorOptions(Options);
	if (not TestTrue(TEXT("Live mirroring turns on for the two outposts"), Bench.Editor.SetIsMirrorOn(true).IsEmpty()))
	{
		return false;
	}
	bool bWarned = false;
	const FDelegateHandle Warning = Bench.Editor.OnNotice.AddLambda([&bWarned](const FText& Notice, const bool bIsProblem)
	{
		bWarned |= bIsProblem && Notice.ToString().Contains(TEXT("An objective or trigger names"), ESearchCase::CaseSensitive);
	});
	Bench.SelectTool(EWorldBuilderTool::Units);
	Bench.Click(South);
	Bench.Editor.StartReplacing();
	Bench.Editor.ReplaceSelection(PropId);
	Bench.Editor.OnNotice.Remove(Warning);
	const FWorldBuilderObject* const ReplacedTwin = Bench.Document->FindObject(Twin);
	if (not TestTrue(TEXT("Replacing the south outpost changes the north target to scenery"), ReplacedTwin && ReplacedTwin->CatalogId == PropId))
	{
		return false;
	}
	TestTrue(TEXT("Replacement warns that the objective's north target has become scenery"), bWarned);
	Bench.Editor.Undo();
	const FWorldBuilderObject* const Restored = Bench.Document->FindObject(Twin);
	TestTrue(TEXT("One undo restores the north outpost under the objective's original key"), Restored && Restored->CatalogId == BuildingId);
	return true;
}

#endif
