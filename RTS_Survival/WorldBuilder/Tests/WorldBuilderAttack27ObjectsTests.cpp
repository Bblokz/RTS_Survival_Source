// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPathing.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderRoadEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectModel.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderPlacement.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack27ObjectsPrivate
{
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadsMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, CatalogMember, UWorldBuilderEditor, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, DocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainScaleMember, UWorldBuilderTerrain, M_LandscapeScale);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainOriginMember, UWorldBuilderTerrain, M_Origin);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, StageCatalogMember, AWorldBuilderObjectStage, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, StageTerrainMember, AWorldBuilderObjectStage, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderModelLibrary>, StageModelsMember, AWorldBuilderObjectStage, M_Models);
	UE_DEFINE_PRIVATE_MEMBER_PTR((TMap<FName, FWorldBuilderObjectModel>), CachedModelsMember, UWorldBuilderModelLibrary, M_Models);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr double CloseCm = 10.0;
	constexpr double SquareHalfCm = 200.0;
	constexpr double WallHeightCm = 200.0;
	constexpr double WallLengthCm = 600.0;
	constexpr double WallHalfWidthCm = 20.0;
	const FName SquareWallId(TEXT("Attack27_SquareWall"));
	const FName EndWallId(TEXT("Attack27_EndPivotWall"));
	const FName PropId(TEXT("Attack27_Prop"));

	FWorldBuilderPointer PointAt(const FVector2D& Place)
	{
		constexpr double EyeCm = 20000.0;
		constexpr double ScreenCmPerPixel = 100.0;
		const FVector2D ScreenOrigin(600.0, 600.0);
		FWorldBuilderPointer Pointer;
		Pointer.bIsOnGround = true;
		Pointer.Ground = FVector(Place, 0.0);
		Pointer.RayStart = FVector(Place, EyeCm);
		Pointer.Project = [ScreenOrigin](const FVector& World, FVector2D& Screen)
		{
			Screen = FVector2D(World) / ScreenCmPerPixel + ScreenOrigin;
			return true;
		};
		Pointer.Project(Pointer.Ground, Pointer.Screen);
		return Pointer;
	}

	/** The public editor tools with a flat terrain and known model bounds, without a level or meshes. */
	struct FBuilder
	{
		UWorldBuilderEditor& Editor;
		UWorldBuilderTerrain& Terrain;
		AWorldBuilderObjectStage& Stage;
		UWorldBuilderCatalog& Catalog;
		UWorldBuilderModelLibrary& Models;
		const TSharedRef<FWorldBuilderDocument> Document;

		explicit FBuilder(const int32 Components = WorldBuilderLimits::SmallMapComponents)
			: Editor(*NewObject<UWorldBuilderEditor>(GetTransientPackage()))
			, Terrain(*NewObject<UWorldBuilderTerrain>(GetTransientPackage()))
			, Stage(*NewObject<AWorldBuilderObjectStage>(GetTransientPackage()))
			, Catalog(*NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
			, Models(*NewObject<UWorldBuilderModelLibrary>(GetTransientPackage()))
			, Document(FWorldBuilderDocument::MakeNew(TEXT("Attack 27 objects"), TEXT("Attack27_Land"), Components))
		{
			constexpr int32 Quads = 32;
			const double Half = Document->Header.GetHalfExtentCm();
			const double QuadCm = Half * 2.0 / Quads;
			Terrain.GetMutableData().Initialise(FIntPoint(Quads, Quads), {});
			Terrain.*TerrainScaleMember = FVector(QuadCm, QuadCm, 1.0);
			Terrain.*TerrainOriginMember = FVector(-Half, -Half, 0.0);
			Stage.*StageCatalogMember = &Catalog;
			Stage.*StageTerrainMember = &Terrain;
			Stage.*StageModelsMember = &Models;
			Editor.*TerrainMember = &Terrain;
			Editor.*StageMember = &Stage;
			Editor.*RoadsMember = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
			Editor.*CatalogMember = &Catalog;
			Editor.*DocumentMember = Document.ToSharedPtr();
			Editor.GetSettings().Tool = EWorldBuilderTool::Objects;
			const FBox Square(FVector(-SquareHalfCm, -SquareHalfCm, 0.0), FVector(SquareHalfCm, SquareHalfCm, WallHeightCm));
			const FBox Long(FVector(0.0, -WallHalfWidthCm, 0.0), FVector(WallLengthCm, WallHalfWidthCm, WallHeightCm));
			AddModel(PropId, EWorldBuilderCategory::Props, Square);
			AddModel(SquareWallId, EWorldBuilderCategory::Walls, Square);
			AddModel(EndWallId, EWorldBuilderCategory::Walls, Long);
		}

		void AddModel(const FName Id, const EWorldBuilderCategory Category, const FBox& Bounds)
		{
			FWorldBuilderCatalogEntry& Entry = Catalog.Entries.AddDefaulted_GetRef();
			Entry.Id = Id;
			Entry.Category = Category;
			FWorldBuilderObjectModel Model;
			Model.Bounds = Bounds;
			(Models.*CachedModelsMember).Add(Id, MoveTemp(Model));
		}

		int32 Put(const FName Id, const FVector2D& Place)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = Id;
			Object.Position = Place;
			const int32 Key = Document->AddObject(Object);
			Stage.SyncObject(Key, Document->FindObject(Key));
			return Key;
		}

		void SnapTo(const int32 SizeM)
		{
			Editor.ChangeView([SizeM](FWorldBuilderViewOptions& View)
			{
				View.bSnaps = true;
				View.GridSizeM = SizeM;
			});
		}

		void DragRow(const FName Id, const FVector2D& From, const FVector2D& To)
		{
			constexpr float FrameSeconds = 0.05f;
			Editor.GetSettings().PlaceId = Id;
			Editor.ApplySettings();
			Editor.PressPrimary(PointAt(From));
			Editor.HoldPrimary(PointAt(To), FrameSeconds);
			Editor.ReleasePrimary(PointAt(To));
		}

		void MakeSlope(const double RisePerCm)
		{
			FWorldBuilderTerrainData& Data = Terrain.GetMutableData();
			const FIntPoint Count = Data.GetVertexCount();
			for (int32 Row = 0; Row < Count.Y; ++Row)
			{
				for (int32 Column = 0; Column < Count.X; ++Column)
				{
					const double WorldX = Terrain.VertexToWorld(FVector2D(Column, Row)).X;
					Data.SetHeight(Column, Row, static_cast<float>(WorldX * RisePerCm));
				}
			}
		}
	};

	struct FRoadBuilder
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Attack 27 roads"), TEXT("Attack27_Land"), WorldBuilderLimits::SmallMapComponents);
		FWorldBuilderHistory History;
		FWorldBuilderRoadEditor Roads;

		FRoadBuilder()
		{
			Roads.Begin(*Document, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); }, [] {});
		}

		void Click(const FVector2D& Ground)
		{
			constexpr bool bStartsNew = false;
			Roads.Press(Ground, bStartsNew);
			Roads.Release();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27ObjectsMoveBetweenCornersTest,
	"RTS.WorldBuilder.Attack27.ObjectsMoveBetweenCorners", WorldBuilderAttack27ObjectsPrivate::Flags)

bool FWorldBuilderAttack27ObjectsMoveBetweenCornersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27ObjectsPrivate;
	FBuilder Builder(WorldBuilderLimits::LargeMapComponents);
	const double Half = Builder.Document->Header.GetHalfExtentCm();
	const FVector2D NearCorner(Half - SquareHalfCm);
	const FVector2D FarCorner = -NearCorner;
	const int32 Key = Builder.Put(PropId, FarCorner);
	Builder.Editor.SelectAll();
	if (not TestTrue(TEXT("Hold G starts moving the selected prop"),
	                  Builder.Editor.PressKey(EWorldBuilderGizmoMode::Move, PointAt(FarCorner))))
	{
		return false;
	}
	Builder.Editor.HoldKey(PointAt(NearCorner));
	Builder.Editor.ReleaseKey();
	const FWorldBuilderObject* const Moved = Builder.Document->FindObject(Key);
	TestTrue(TEXT("On the largest map the prop follows the mouse all the way to the opposite corner"),
	         Moved && Moved->Position.Equals(NearCorner, CloseCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27ObjectsPasteGridAtCornerTest,
	"RTS.WorldBuilder.Attack27.ObjectsPasteGridAtCorner", WorldBuilderAttack27ObjectsPrivate::Flags)

bool FWorldBuilderAttack27ObjectsPasteGridAtCornerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27ObjectsPrivate;
	constexpr int32 GridMetres = 5;
	FBuilder Builder;
	Builder.SnapTo(GridMetres);
	const double GridCm = Builder.Editor.GetView().GetGridSizeCm();
	const double Half = Builder.Document->Header.GetHalfExtentCm();
	for (const double X : {-GridCm, 0.0, GridCm})
	{
		Builder.Put(PropId, FVector2D(X, 0.0));
	}
	Builder.Editor.SelectAll();
	Builder.Editor.CopySelection();
	Builder.Editor.Paste(FVector2D(Half));
	constexpr int32 CopiedCount = 3;
	if (not TestEqual(TEXT("Paste adds and selects all three props"), Builder.Editor.GetSelection().Num(), CopiedCount))
	{
		return false;
	}
	for (const int32 Key : Builder.Editor.GetSelection())
	{
		const FWorldBuilderObject* const Copy = Builder.Document->FindObject(Key);
		TestTrue(TEXT("Pasting at the corner keeps every aligned prop on an in-bounds grid intersection"),
		         Copy && Copy->Position.Equals(WorldBuilderGrid::Snap(Copy->Position, GridCm, Half)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27ObjectsDuplicateGroupBesideTest,
	"RTS.WorldBuilder.Attack27.ObjectsDuplicateGroupBeside", WorldBuilderAttack27ObjectsPrivate::Flags)

bool FWorldBuilderAttack27ObjectsDuplicateGroupBesideTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27ObjectsPrivate;
	constexpr int32 GridMetres = 20;
	FBuilder Builder;
	Builder.SnapTo(GridMetres);
	const FVector2D First = FVector2D::ZeroVector;
	const FVector2D Second(Builder.Editor.GetView().GetGridSizeCm());
	Builder.Put(PropId, First);
	Builder.Put(PropId, Second);
	Builder.Editor.SelectAll();
	Builder.Editor.DuplicateSelection();
	constexpr int32 CopiedCount = 2;
	TestEqual(TEXT("Duplicate places two copies beside the two originals"), Builder.Editor.GetSelection().Num(), CopiedCount);
	for (const int32 Key : Builder.Editor.GetSelection())
	{
		const FWorldBuilderObject* const Copy = Builder.Document->FindObject(Key);
		TestTrue(TEXT("Each copy is beside the selection and clear of both originals"),
		         Copy && not Copy->Position.Equals(First, CloseCm) && not Copy->Position.Equals(Second, CloseCm));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27ObjectsJoinSquareWallTest,
	"RTS.WorldBuilder.Attack27.ObjectsJoinSquareWall", WorldBuilderAttack27ObjectsPrivate::Flags)

bool FWorldBuilderAttack27ObjectsJoinSquareWallTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27ObjectsPrivate;
	FBuilder Builder;
	const int32 Original = Builder.Put(SquareWallId, FVector2D::ZeroVector);
	constexpr double ClickPastEndCm = 30.0;
	constexpr double DragEndCm = 1400.0;
	Builder.DragRow(SquareWallId, FVector2D(SquareHalfCm + ClickPastEndCm, 0.0), FVector2D(DragEndCm, 0.0));
	double FirstCopyX = TNumericLimits<double>::Max();
	for (const FWorldBuilderObject& Object : Builder.Document->Objects)
	{
		if (Object.Key != Original)
		{
			FirstCopyX = FMath::Min(FirstCopyX, Object.Position.X);
		}
	}
	TestTrue(TEXT("A wall dragged from the free face of a square wall joins it without burying half the piece"),
	         FMath::IsNearlyEqual(FirstCopyX - SquareHalfCm, SquareHalfCm, CloseCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27ObjectsEndPivotWallOnSlopeTest,
	"RTS.WorldBuilder.Attack27.ObjectsEndPivotWallOnSlope", WorldBuilderAttack27ObjectsPrivate::Flags)

bool FWorldBuilderAttack27ObjectsEndPivotWallOnSlopeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27ObjectsPrivate;
	constexpr double RisePerCm = 0.6;
	constexpr double DragEndCm = 1800.0;
	FBuilder Builder;
	Builder.MakeSlope(RisePerCm);
	Builder.DragRow(EndWallId, FVector2D::ZeroVector, FVector2D(DragEndCm, 0.0));
	TestTrue(TEXT("Dragging up the slope lays more than one wall piece"), Builder.Document->Objects.Num() > 1);
	const FWorldBuilderCatalogEntry* const Entry = Builder.Catalog.FindEntry(EndWallId);
	if (not TestNotNull(TEXT("The wall model has its pivot at one end"), Entry))
	{
		return false;
	}
	for (const FWorldBuilderObject& Piece : Builder.Document->Objects)
	{
		const FTransform Shown = WorldBuilderPlacement::GetObjectTransform(Builder.Terrain, *Entry, Piece);
		const FVector LowEnd = Shown.TransformPosition(FVector::ZeroVector);
		const FVector HighEnd = Shown.TransformPosition(FVector(WallLengthCm, 0.0, 0.0));
		TestTrue(TEXT("An end-pivoted wall leans so both bottom ends touch the slope"),
		         FMath::IsNearlyEqual(LowEnd.Z, static_cast<double>(Builder.Terrain.GetGroundZ(LowEnd)), CloseCm)
		         && FMath::IsNearlyEqual(HighEnd.Z, static_cast<double>(Builder.Terrain.GetGroundZ(HighEnd)), CloseCm));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27ObjectsUndoRoadInsertSelectionTest,
	"RTS.WorldBuilder.Attack27.ObjectsUndoRoadInsertSelection", WorldBuilderAttack27ObjectsPrivate::Flags)

bool FWorldBuilderAttack27ObjectsUndoRoadInsertSelectionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27ObjectsPrivate;
	constexpr double SpacingCm = 2000.0;
	const FVector2D First(-SpacingCm, 0.0);
	const FVector2D Middle = FVector2D::ZeroVector;
	const FVector2D Last(SpacingCm, 0.0);
	const FVector2D Inserted = (Middle + Last) * 0.5;
	FRoadBuilder Builder;
	Builder.Click(First);
	Builder.Click(Middle);
	Builder.Click(Last);
	Builder.Click(First);
	Builder.Click(Inserted);
	const auto GetSelectedPlace = [&Builder]() -> TOptional<FVector2D>
	{
		const FWorldBuilderRoad* const Road = Builder.Roads.GetSelectedRoad();
		const int32 Point = Builder.Roads.GetSelectedPoint();
		return Road && Road->Points.IsValidIndex(Point) ? TOptional<FVector2D>(Road->Points[Point]) : TOptional<FVector2D>();
	};
	TestTrue(TEXT("Clicking between road points selects the newly inserted point"), GetSelectedPlace().Get(First).Equals(Inserted, CloseCm));
	(void)Builder.History.Undo(*Builder.Document, Builder.Document->Terrain);
	Builder.Roads.CheckSelection();
	const TOptional<FVector2D> Selected = GetSelectedPlace();
	TestTrue(TEXT("Undo restores the original road points"),
	         Builder.Document->Roads.Num() == 1 && Builder.Document->Roads[0].Points == TArray<FVector2D>{First, Middle, Last});
	TestTrue(TEXT("Undoing a new point does not select the unrelated last point for Delete"),
	         not Selected.IsSet() || Selected->Equals(First, CloseCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack27ObjectsRoadAtPointLimitTest,
	"RTS.WorldBuilder.Attack27.ObjectsRoadAtPointLimit", WorldBuilderAttack27ObjectsPrivate::Flags)

bool FWorldBuilderAttack27ObjectsRoadAtPointLimitTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack27ObjectsPrivate;
	FRoadBuilder Builder;
	constexpr double StepCm = 700.0;
	const FVector2D First(-Builder.Document->Header.GetHalfExtentCm(), 0.0);
	for (int32 Index = 0; Index < WorldBuilderRoadLimits::MaxPoints; ++Index)
	{
		Builder.Click(First + FVector2D(Index * StepCm, 0.0));
	}
	const FWorldBuilderRoad* const Road = Builder.Roads.GetSelectedRoad();
	if (not TestTrue(TEXT("All points through the advertised limit can be laid"),
	                  Road && Road->Points.Num() == WorldBuilderRoadLimits::MaxPoints && not Builder.Roads.GetIsFull()))
	{
		return false;
	}
	Builder.Click(First + FVector2D(WorldBuilderRoadLimits::MaxPoints * StepCm, 0.0));
	const FWorldBuilderRoad* const After = Builder.Roads.GetSelectedRoad();
	TestTrue(TEXT("One point past the limit is refused without losing any of the road"),
	         After && After->Points.Num() == WorldBuilderRoadLimits::MaxPoints && Builder.Roads.GetIsFull());
	TestFalse(TEXT("Once the road is full the mouse guide no longer offers another point"), Builder.Roads.GetIsLaying());
	return true;
}

#endif
