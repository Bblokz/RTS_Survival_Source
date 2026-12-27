// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectModel.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderPlacement.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack28ObjectsPrivate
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
	constexpr int32 MapQuads = WorldBuilderLimits::SmallMapComponents * WorldBuilderLimits::ComponentQuads;
	constexpr float FrameSeconds = 0.05f;
	const FName PropId(TEXT("Attack28_Prop"));
	const FName DoodadId(TEXT("doodad_attack28"));
	const FName WallId(TEXT("Attack28_Wall"));

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		return FWorldBuilderDocument::MakeNew(TEXT("Attack 28 objects"), TEXT("Attack28_Land"), WorldBuilderLimits::SmallMapComponents);
	}

	FWorldBuilderPointer PointAt(const FVector2D& Place)
	{
		FWorldBuilderPointer Pointer;
		Pointer.bIsOnGround = true;
		Pointer.Ground = FVector(Place, 0.0);
		constexpr double EyeHeightCm = 20000.0;
		Pointer.RayStart = FVector(Place, EyeHeightCm);
		return Pointer;
	}

	/** Supplies flat ground and cached bounds without opening a level or loading assets. */
	struct FBuilder
	{
		const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
		UWorldBuilderEditor& Editor = *NewObject<UWorldBuilderEditor>(GetTransientPackage());
		UWorldBuilderTerrain& Terrain = *NewObject<UWorldBuilderTerrain>(GetTransientPackage());
		AWorldBuilderObjectStage& Stage = *NewObject<AWorldBuilderObjectStage>(GetTransientPackage());
		UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		UWorldBuilderModelLibrary& Models = *NewObject<UWorldBuilderModelLibrary>(GetTransientPackage());

		FBuilder()
		{
			const double Half = Document->Header.GetHalfExtentCm();
			const double QuadCm = Half * 2.0 / MapQuads;
			Terrain.GetMutableData().Initialise(FIntPoint(MapQuads, MapQuads), {FName(TEXT("Grass"))});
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
		}

		void AddModel(const FName Id, const EWorldBuilderCategory Category, const FVector2D& HalfSize)
		{
			FWorldBuilderCatalogEntry& Entry = Catalog.Entries.AddDefaulted_GetRef();
			Entry.Id = Id;
			Entry.Category = Category;
			constexpr double ModelHeightCm = 200.0;
			FWorldBuilderObjectModel Model;
			Model.Bounds = FBox(FVector(-HalfSize, 0.0), FVector(HalfSize, ModelHeightCm));
			(Models.*CachedModelsMember).Add(Id, MoveTemp(Model));
		}

		void Click(const FVector2D& Place)
		{
			const FWorldBuilderPointer Pointer = PointAt(Place);
			Editor.PressPrimary(Pointer);
			Editor.ReleasePrimary(Pointer);
		}

		void DragRow(const FVector2D& From, const FVector2D& To)
		{
			Editor.PressPrimary(PointAt(From));
			const FWorldBuilderPointer End = PointAt(To);
			Editor.HoldPrimary(End, FrameSeconds);
			Editor.ReleasePrimary(End);
		}

		TSharedPtr<FWorldBuilderDocument> Reopen(FText& Error)
		{
			Editor.SyncDocument();
			return FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
		}
	};

	struct FRoadBuilder
	{
		const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
		FWorldBuilderRoadEditor Roads;
		FWorldBuilderHistory History;

		FRoadBuilder()
		{
			Roads.Begin(*Document, [this](FWorldBuilderEdit&& Edit)
			{
				History.Add(MoveTemp(Edit));
			}, [] {});
		}

		void Click(const FVector2D& Place)
		{
			constexpr bool bStartsNew = false;
			Roads.Press(Place, bStartsNew);
			Roads.Release();
		}
	};

	void MakeEastSlope(FBuilder& Builder, const double RisePerCm)
	{
		FWorldBuilderTerrainData& Data = Builder.Terrain.GetMutableData();
		for (int32 Row = 0; Row <= MapQuads; ++Row)
		{
			const double East = Builder.Terrain.VertexToWorld(FVector2D(0.0, Row)).Y;
			for (int32 Column = 0; Column <= MapQuads; ++Column)
			{
				Data.SetHeight(Column, Row, static_cast<float>(East * RisePerCm));
			}
		}
	}

	double GetWallEndY(const FBuilder& Builder, const FWorldBuilderObject& Piece, const double LocalEndY)
	{
		const FTransform Transform = WorldBuilderPlacement::GetObjectTransform(Builder.Terrain, *Builder.Catalog.FindEntry(WallId), Piece);
		return Transform.TransformPosition(FVector(0.0, LocalEndY, 0.0)).Y;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28ObjectsUndoHiddenReplacementTest,
	"RTS.WorldBuilder.Attack28.ObjectsUndoHiddenReplacement", WorldBuilderAttack28ObjectsPrivate::Flags)

bool FWorldBuilderAttack28ObjectsUndoHiddenReplacementTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28ObjectsPrivate;
	FBuilder Builder;
	constexpr double HalfSizeCm = 100.0;
	Builder.AddModel(PropId, EWorldBuilderCategory::Props, FVector2D(HalfSizeCm));
	Builder.AddModel(DoodadId, EWorldBuilderCategory::Doodads, FVector2D(HalfSizeCm));
	Builder.Editor.ChooseObject(PropId);
	Builder.Click(FVector2D::ZeroVector);
	Builder.Editor.Cancel();
	Builder.Editor.SelectAll();
	Builder.Editor.StartReplacing();
	Builder.Editor.GetSettings().Tool = EWorldBuilderTool::Doodads;
	Builder.Editor.ShowLayersFor(EWorldBuilderTool::Doodads);
	Builder.Editor.ApplySettings();
	Builder.Editor.ReplaceSelection(DoodadId);
	if (not TestTrue(TEXT("A replacement stays selected on its new layer"),
	                 Builder.Editor.GetSelection().Num() == 1 && Builder.Document->Objects.Num() == 1
	                 && Builder.Document->Objects[0].CatalogId == DoodadId))
	{
		return false;
	}
	const int32 Key = Builder.Document->Objects[0].Key;
	Builder.Editor.ChangeView([](FWorldBuilderViewOptions& View)
	{
		View.SetIsShown(EWorldBuilderLayer::Objects, false);
	});
	Builder.Editor.Undo();
	const FWorldBuilderObject* const Restored = Builder.Document->FindObject(Key);
	TestTrue(TEXT("Undo has restored the prop at the replacement's key"), Restored && Restored->CatalogId == PropId);
	TestFalse(TEXT("Undo leaves the restored prop layer hidden"), Builder.Editor.GetIsShown(EWorldBuilderLayer::Objects));
	Builder.Editor.DeleteSelection();
	const FWorldBuilderObject* const Left = Builder.Document->FindObject(Key);
	TestTrue(TEXT("Delete leaves the hidden prop restored by Undo on the map"), Left && Left->CatalogId == PropId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28ObjectsUndoFreesRoadPointTest,
	"RTS.WorldBuilder.Attack28.ObjectsUndoFreesRoadPoint", WorldBuilderAttack28ObjectsPrivate::Flags)

bool FWorldBuilderAttack28ObjectsUndoFreesRoadPointTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28ObjectsPrivate;
	FRoadBuilder Builder;
	constexpr double StepCm = 700.0;
	const double StartX = -Builder.Document->Header.GetHalfExtentCm();
	const auto At = [StartX](const int32 Index)
	{
		return FVector2D(StartX + Index * StepCm, 0.0);
	};
	for (int32 Index = 0; Index <= WorldBuilderRoadLimits::MaxPoints; ++Index)
	{
		Builder.Click(At(Index));
	}
	if (not TestTrue(TEXT("An attempted point above the limit stops the continuation guide"), Builder.Roads.GetIsFull()))
	{
		return false;
	}
	(void)Builder.History.Undo(*Builder.Document, Builder.Document->Terrain);
	Builder.Roads.CheckSelection();
	const FWorldBuilderRoad* const Shorter = Builder.Roads.GetSelectedRoad();
	TestTrue(TEXT("Undo frees a point on the selected road"), Shorter && Shorter->Points.Num() == WorldBuilderRoadLimits::MaxPoints - 1);
	TestTrue(TEXT("The continuation guide comes back as soon as Undo makes room for a point"), Builder.Roads.GetIsLaying());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28ObjectsContinueLeaningSquareWallTest,
	"RTS.WorldBuilder.Attack28.ObjectsContinueLeaningSquareWall", WorldBuilderAttack28ObjectsPrivate::Flags)

bool FWorldBuilderAttack28ObjectsContinueLeaningSquareWallTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28ObjectsPrivate;
	FBuilder Builder;
	constexpr double HalfSizeCm = 300.0;
	constexpr double RisePerCm = 0.7;
	constexpr double FirstDragCm = 1800.0;
	constexpr double ClickBeyondCm = 40.0;
	constexpr double NextDragCm = 1100.0;
	constexpr double JoinToleranceCm = 10.0;
	Builder.AddModel(WallId, EWorldBuilderCategory::Walls, FVector2D(HalfSizeCm));
	MakeEastSlope(Builder, RisePerCm);
	Builder.Editor.ChooseObject(WallId);
	Builder.DragRow(FVector2D::ZeroVector, FVector2D(0.0, FirstDragCm));
	const TArray<FWorldBuilderObject> FirstRow = Builder.Document->Objects;
	if (not TestTrue(TEXT("The first row slopes uphill eastward"), FirstRow.Num() > 1 && not FMath::IsNearlyZero(FirstRow.Last().Roll)))
	{
		return false;
	}
	const double OldEnd = GetWallEndY(Builder, FirstRow.Last(), HalfSizeCm);
	Builder.DragRow(FVector2D(0.0, OldEnd + ClickBeyondCm), FVector2D(0.0, OldEnd + NextDragCm));
	if (not TestTrue(TEXT("The second drag adds more wall pieces"), Builder.Document->Objects.Num() > FirstRow.Num()))
	{
		return false;
	}
	Builder.Editor.Undo();
	TestTrue(TEXT("Undo removes only the second row"), Builder.Document->Objects == FirstRow);
	Builder.Editor.Redo();
	if (not TestTrue(TEXT("Redo restores the second row"), Builder.Document->Objects.IsValidIndex(FirstRow.Num())))
	{
		return false;
	}
	const double NewStart = GetWallEndY(Builder, Builder.Document->Objects[FirstRow.Num()], -HalfSizeCm);
	TestTrue(TEXT("The two rows meet without a gap or deep overlap where the second drag starts"),
	         FMath::Abs(NewStart - OldEnd) <= JoinToleranceCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28ObjectsSaveWallOverRidgeTest,
	"RTS.WorldBuilder.Attack28.ObjectsSaveWallOverRidge", WorldBuilderAttack28ObjectsPrivate::Flags)

bool FWorldBuilderAttack28ObjectsSaveWallOverRidgeTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28ObjectsPrivate;
	FBuilder Builder;
	constexpr float RidgeHeightCm = 3000.f;
	constexpr double LongWallHalfCm = 500.0;
	constexpr double ShortWallHalfCm = 100.0;
	constexpr double DragEndCm = 1900.0;
	Builder.AddModel(WallId, EWorldBuilderCategory::Walls, FVector2D(LongWallHalfCm, ShortWallHalfCm));
	Builder.Terrain.GetMutableData().SetHeight(MapQuads / 2, MapQuads / 2, RidgeHeightCm);
	Builder.Editor.ChooseObject(WallId);
	Builder.DragRow(FVector2D::ZeroVector, FVector2D(DragEndCm, 0.0));
	Builder.Editor.Undo();
	Builder.Editor.Redo();
	if (not TestTrue(TEXT("The wall row over the ridge is present after Redo"), Builder.Document->Objects.Num() > 1))
	{
		return false;
	}
	const TArray<FWorldBuilderObject> Before = Builder.Document->Objects;
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Opened = Builder.Reopen(Error);
	if (not TestTrue(FString::Printf(TEXT("The map opens with the whole row. %s"), *Error.ToString()),
	                 Opened.IsValid() && Opened->Objects.Num() == Before.Num()))
	{
		return false;
	}
	TestEqual(TEXT("The first piece sits at the same height over the ridge after reopening"), Opened->Objects[0].LiftCm, Before[0].LiftCm);
	return true;
}

#endif
