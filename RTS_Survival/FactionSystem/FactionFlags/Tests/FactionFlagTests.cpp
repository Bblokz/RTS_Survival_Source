// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirector.h"
#include "RTS_Survival/Enemy/EnemyDirector/EnemyDirectorPlayersSubsystem.h"
#include "RTS_Survival/FactionSystem/FactionFlags/FRTS_FactionFlags.h"
#include "RTS_Survival/FactionSystem/Factions/Factions.h"
#include "RTS_Survival/FactionSystem/TeamColor/FRTS_TeamColor.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/MinimapIconDataAsset.h"
#include "RTS_Survival/GameUI/MiniMap/CustomIcons/RTSMinimapDeveloperSettings.h"

namespace FactionFlagTests
{
	constexpr int32 HumanPlayer = 1;
	constexpr int32 FirstAI = 2;
	constexpr int32 SecondAI = 3;
	constexpr int32 StrikeTile = 0;
	constexpr int32 BreakthroughTile = 1;
	constexpr int32 ShieldTile = 2;
	constexpr int32 ForgeTile = 4;
	constexpr int32 HarvestTile = 5;
	constexpr int32 TilesPerAxis = 4;

	const TCHAR* const MasterMaterials =
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/");

	/** A small game world without a map; nothing begins play in it. */
	class FScopedWorld
	{
	public:
		FScopedWorld()
			: M_World(UWorld::CreateWorld(EWorldType::Game, false))
		{
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(M_World);
		}

		~FScopedWorld()
		{
			GEngine->DestroyWorldContext(M_World);
			M_World->DestroyWorld(false);
		}

		UWorld& Get() const { return *M_World; }

	private:
		UWorld* M_World;
	};

	UStaticMeshComponent* AddMesh(AActor& Actor, UMaterialInterface* const Material)
	{
		auto* const Mesh = NewObject<UStaticMeshComponent>(&Actor);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		Mesh->SetMaterial(0, Material);
		Mesh->RegisterComponent();
		return Mesh;
	}

	float GetPaintValue(const UPrimitiveComponent& Primitive, const int32 Channel)
	{
		const TArray<float>& Data = Primitive.GetCustomPrimitiveData().Data;
		const int32 Index = FRTS_TeamColor::TeamColorPrimitiveDataIndex + Channel;
		return Data.IsValidIndex(Index) ? Data[Index] : 0.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFactionFlagTilesTest, "RTS.FactionFlags.Tiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFactionFlagTilesTest::RunTest(const FString&)
{
	using namespace FactionFlagTests;
	const FScopedWorld World;
	auto* const Directors = World.Get().GetSubsystem<UEnemyDirectorPlayersSubsystem>();
	if (not TestNotNull(TEXT("Director table"), Directors))
	{
		return false;
	}
	constexpr auto Strike = ERTSFaction::GerStrikeDivision;
	const auto TileOf = [&World](const ERTSFaction Faction, const int32 Player)
	{
		return FRTS_FactionFlags::GetFlagIndexOfOwner(&World.Get(), Faction, Player);
	};
	TestEqual(TEXT("Strike Division"), TileOf(Strike, HumanPlayer), StrikeTile);
	TestEqual(TEXT("Breakthrough"), TileOf(ERTSFaction::GerBreakthroughDoctrine, HumanPlayer), BreakthroughTile);
	TestEqual(TEXT("AI without a director has the star"), TileOf(Strike, FirstAI), ShieldTile);

	Directors->SetPlayerEnemyDirector(FirstAI, EEnemyDirector::DirectorOfHarvest);
	Directors->SetPlayerEnemyDirector(SecondAI, EEnemyDirector::DirectorOfForge);
	TestEqual(TEXT("Harvest"), TileOf(Strike, FirstAI), HarvestTile);
	TestEqual(TEXT("Forge beside it"), TileOf(Strike, SecondAI), ForgeTile);
	TestEqual(TEXT("The player keeps its own"), TileOf(Strike, HumanPlayer), StrikeTile);
	Directors->SetPlayerEnemyDirector(FirstAI, EEnemyDirector::DirectorOfShield);
	TestEqual(TEXT("Back to the star"), TileOf(Strike, FirstAI), ShieldTile);

	for (const TCHAR* const Name : {TEXT("FactionAtlas"), TEXT("FactionAtlas_Mask")})
	{
		const auto* const Atlas = LoadObject<UTexture2D>(nullptr,
			*FString::Printf(TEXT("%sFactionFlags/%s.%s"), MasterMaterials, Name, Name));
		if (TestNotNull(Name, Atlas))
		{
			TestEqual(TEXT("Square"), Atlas->GetSizeX(), Atlas->GetSizeY());
			TestEqual(TEXT("Whole tiles"), Atlas->GetSizeX() % TilesPerAxis, 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFactionFlagPaintTest, "RTS.FactionFlags.Paint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFactionFlagPaintTest::RunTest(const FString&)
{
	using namespace FactionFlagTests;
	const FScopedWorld World;
	auto* const Actor = World.Get().SpawnActor<AActor>();
	auto* const Wood = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	const UStaticMeshComponent& Pole = *AddMesh(*Actor, Wood);
	TArray<UStaticMeshComponent*> Flags;
	for (const TCHAR* const Path : {
		TEXT("FactionFlags/MI_StrikeDivisionBanner.MI_StrikeDivisionBanner"),
		TEXT("FactionFlags/MI_BreakthroughBanner.MI_BreakthroughBanner"),
		TEXT("FactionFlags/MI_StrikeDivisionPole.MI_StrikeDivisionPole"),
		TEXT("FactionFlags/MI_BreakthroughPole.MI_BreakthroughPole")})
	{
		auto* const Material = LoadObject<UMaterialInterface>(nullptr, *(FString(MasterMaterials) + Path));
		if (TestNotNull(Path, Material))
		{
			Flags.Add(AddMesh(*Actor, Material));
			TestTrue(FString::Printf(TEXT("%s takes a team colour"), Path), FRTS_FactionFlags::GetIsFlagMesh(*Flags.Last()));
		}
	}
	const FLinearColor Blue(0.05f, 0.2f, 0.9f, 1.f);
	FRTS_FactionFlags::PaintFlags(*Actor, Blue);
	for (const UStaticMeshComponent* const Flag : Flags)
	{
		TestEqual(TEXT("Flag is blue"), GetPaintValue(*Flag, 2), Blue.B);
		TestEqual(TEXT("Flag is painted"), GetPaintValue(*Flag, 3), 1.f);
	}
	TestEqual(TEXT("The pole keeps its own look"), GetPaintValue(Pole, 3), 0.f);
	FRTS_FactionFlags::PaintFlags(*Actor, FLinearColor::Transparent);
	for (const UStaticMeshComponent* const Flag : Flags)
	{
		TestEqual(TEXT("Camo gives the original flag back"), GetPaintValue(*Flag, 3), 0.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFactionFlagMinimapTest, "RTS.FactionFlags.MinimapIcons",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FFactionFlagMinimapTest::RunTest(const FString&)
{
	const auto* const Settings = GetDefault<URTSMinimapDeveloperSettings>();
	const auto* const Icons = Settings->M_MinimapIconDataAsset.LoadSynchronous();
	if (not TestNotNull(TEXT("Minimap icons"), Icons))
	{
		return false;
	}
	const UEnum* const Types = StaticEnum<EMinimapIconType>();
	int32 FlagCount = 0;
	for (const TPair<EMinimapIconType, FMinimapIcon>& Icon : Icons->M_MinimapIcons)
	{
		const FString Name = Types->GetNameStringByValue(static_cast<int64>(Icon.Key));
		const bool bIsFlag = Name.StartsWith(TEXT("SupplyFlag_")) || Name.StartsWith(TEXT("DFStation_"));
		if (not bIsFlag || not IsValid(Icon.Value.M_Texture))
		{
			continue;
		}
		++FlagCount;
		TestNotNull(*FString::Printf(TEXT("%s has a team colour part"), *Name), Icon.Value.M_TeamColorTexture.Get());
	}
	constexpr int32 ExpectedFlags = 9;
	TestEqual(TEXT("Five supply flags and four listening stations"), FlagCount, ExpectedFlags);
	return true;
}

#endif
