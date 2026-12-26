// Copyright (C) Bas Blokzijl - All rights reserved.

// The statements about the light, lamps, local fog, sounds, effects, the camera, ranks, repairs, resource fields, energy and
// buried vehicles, and what a map keeps for them, without a level.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <limits>

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTriggerFile.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStatementTexts.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerCheck.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderMapLook.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerEffects.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderTriggerRunner.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAtmosphereTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using EType = EWorldBuilderFieldType;
	using ESide = EWorldBuilderTriggerSide;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 RegionKey = 11;
	constexpr int32 ForceKey = 12;
	constexpr int32 Seed = 1945;
	constexpr float LookSeconds = 2.f;
	constexpr int32 OldVersion = 4;
	constexpr int32 NewVersion = 6;
	const FVector2D RegionPlace(9000.0, 9000.0);

	// Everything that came with list 5, in the order of the enum.
	constexpr EKind First = EKind::PlayAmbience;
	constexpr EKind Last = EKind::VehicleDugOut;

	TArray<FWorldBuilderStatementInfo> ListNew()
	{
		return WorldBuilderStatements::GetAll().FilterByPredicate([](const FWorldBuilderStatementInfo& Info)
		{
			return Info.Kind >= First && Info.Kind <= Last;
		});
	}

	/** A match of which the test decides what the new questions find. */
	class FSupplyWorld final : public IWorldBuilderTriggerWorld
	{
	public:
		float Resources = 100.f;
		bool bIsShort = false;
		int32 DugOut = 0;
		TArray<FWorldBuilderStatement> Done;

		virtual int32 CountUnitsIn(int32, ESide) const override { return 0; }
		virtual int32 CountArrivals(int32) const override { return 1; }
		virtual int32 CountLiving(int32) const override { return 1; }
		virtual int32 GetObjectiveLeft(int32) const override { return 1; }
		virtual int32 GetResource(EWorldBuilderTriggerResource, ESide) const override { return 0; }
		virtual ERTSGameDifficulty GetDifficulty() const override { return ERTSGameDifficulty::Normal; }
		virtual bool GetIsBaseAttacked(uint8) const override { return false; }
		virtual float GetResourcesLeft(const int32 Key) const override { return Key == RegionKey ? Resources : 100.f; }
		virtual bool GetIsShortOfEnergy(const ESide Asked) const override { return Asked == ESide::Players && bIsShort; }
		virtual int32 CountDugOut(const int32 Key, const ESide Asked) const override
		{
			return Key == RegionKey && Asked == ESide::Players ? DugOut : 0;
		}
		virtual void Report(const FString&) override {}
		virtual int32 Execute(int32, int32, const FWorldBuilderStatement& Statement) override
		{
			Done.Add(Statement);
			return INDEX_NONE;
		}
	};

	/** @return Whether a trigger with this condition runs at the start. */
	bool GetHoldsAtStart(FSupplyWorld& World, const FWorldBuilderStatement& Condition)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::WinMatch)});
		Trigger.Conditions = {Condition};
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed);
		Runner.Advance(LookSeconds);
		return Runner.GetRuns(0) > 0;
	}

	/** @return The runs of a repeating trigger after each look; the change sets up the world before it. */
	TArray<int32> WatchLooks(const FWorldBuilderStatement& Event, const TArray<bool>& Looks,
	                         const TFunctionRef<void(FSupplyWorld&, bool)> Change)
	{
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {Event}, {MakeStatement(EKind::WinMatch)});
		Trigger.MaxRuns = WorldBuilderTriggerLimits::NoMaxRuns;
		Trigger.PauseSeconds = WorldBuilderTriggerLimits::MinPauseSeconds;
		FSupplyWorld World;
		FWorldBuilderTriggerRunner Runner({Trigger}, World, Seed);
		TArray<int32> Runs;
		for (const bool bNow : Looks)
		{
			Change(World, bNow);
			Runner.Advance(LookSeconds);
			Runs.Add(Runner.GetRuns(0));
		}
		return Runs;
	}

	/** A mission with a region and a wave. */
	FWorldBuilderMission MakeSmallMission()
	{
		FWorldBuilderMission Mission;
		FWorldBuilderPoint& Region = Mission.Points.AddDefaulted_GetRef();
		Region.Key = RegionKey;
		Region.Shape = EWorldBuilderRegionShape::Circle;
		Region.HalfSize = FVector2D(1000.0, 1000.0);
		Region.Position = RegionPlace;
		FWorldBuilderGroup& Wave = Mission.Groups.AddDefaulted_GetRef();
		Wave.Key = ForceKey;
		Wave.Type = EWorldBuilderGroupType::AttackWave;
		return Mission;
	}

	/** @return Whether the bytes were read without a problem. */
	bool ReadAgain(FWorldBuilderMission& Written, FWorldBuilderMission& OutRead)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		WorldBuilderTriggerFile::Serialize(Writer, Written);
		OutRead = MakeSmallMission();
		FMemoryReader Reader(Bytes);
		WorldBuilderTriggerFile::Serialize(Reader, OutRead);
		return not Reader.IsError() && Reader.AtEnd();
	}

	/** @return A statement about the region or the wave of which no other value is what a new one starts with. */
	FWorldBuilderStatement MakeUnusual(const FWorldBuilderStatementInfo& Info)
	{
		FWorldBuilderStatement Statement = MakeStatement(Info.Kind);
		for (const FWorldBuilderFieldInfo& Field : Info.Fields)
		{
			const EType Type = WorldBuilderFields::GetType(Field.Field);
			if (Type == EType::Key)
			{
				Statement.SetKey(Field.Field, Field.Field == EField::Target ? ForceKey : RegionKey);
			}
			if (Type == EType::Number)
			{
				const bool bIsAtMost = FMath::IsNearlyEqual(Statement.GetNumber(Field.Field), Field.Max);
				Statement.SetNumber(Field.Field, bIsAtMost ? Field.Min : Field.Max);
			}
			if (Type == EType::Choice && Field.Field == EField::Side)
			{
				Statement.Side = ESide::SecondPlayer;
			}
			if (Type == EType::Choice && Field.Field != EField::Side)
			{
				const uint8 MostChoice = static_cast<uint8>(WorldBuilderFields::GetChoiceCount(Field.Field) - 1);
				Statement.SetChoice(Field.Field, MostChoice);
			}
		}
		return Statement;
	}

	/** @return A mission of one trigger with this statement in the list where it belongs. */
	FWorldBuilderMission MakeMissionWith(const EWorldBuilderStatementRole Role, const FWorldBuilderStatement& Statement)
	{
		FWorldBuilderMission Mission = MakeSmallMission();
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {}, {});
		Trigger.GetStatements(Role).Add(Statement);
		Mission.Triggers = {Trigger};
		return Mission;
	}

	int32 ReadFileVersion(const TArray<uint8>& File)
	{
		// Behind the four letters of the kind of file.
		int32 Version = 0;
		FMemory::Memcpy(&Version, &File[sizeof(uint32)], sizeof(Version));
		return Version;
	}

	TSharedRef<FWorldBuilderDocument> MakeEmptyMap()
	{
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), ComponentsPerSide);
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		Document->Header.Type = EWorldBuilderMapType::Mission;
		return Document;
	}

	void AddLampAt(FWorldBuilderDocument& Document, const FVector2D& Position, const bool bIsOff)
	{
		FWorldBuilderLamp& Lamp = Document.Lamps.AddDefaulted_GetRef();
		Lamp.Key = Document.TakeKey();
		Lamp.Position = Position;
		Lamp.Look = WorldBuilderLamps::MakeLook(EWorldBuilderLampKind::StreetLamp);
		Lamp.bIsOffAtStart = bIsOff;
	}

	void AddFogAt(FWorldBuilderDocument& Document, const FVector2D& Position, const bool bIsHidden)
	{
		FWorldBuilderFog& Square = Document.Fog.AddDefaulted_GetRef();
		Square.Key = Document.TakeKey();
		Square.Position = Position;
		Square.Look = WorldBuilderFogs::MakeLook(EWorldBuilderFogKind::CityHaze);
		Square.bIsHiddenAtStart = bIsHidden;
	}

	TSharedPtr<FWorldBuilderDocument> WriteAndRead(const FWorldBuilderDocument& Document)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(Document.ToBytes(), Error);
	}

	/** @return How many errors the map check has for the only line of a trigger, and how many pieces of advice. */
	FIntPoint JudgeLine(FWorldBuilderDocument& Document, const UWorldBuilderCatalog& Catalog, const EKind Kind, const int32 Key)
	{
		const EWorldBuilderStatementRole Role = WorldBuilderStatements::Get(Kind).Role;
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {MakeStatement(EKind::WinMatch)});
		Trigger.GetStatements(Role) = {MakeStatement(Kind, Key)};
		Document.Mission.Triggers = {Trigger};
		FIntPoint Found = FIntPoint::ZeroValue;
		for (const FWorldBuilderTriggerIssue& Each : WorldBuilderTriggerCheck::Find(Document, Catalog))
		{
			const bool bIsAboutLine = Each.TriggerId == 1 && Each.Place.Index != INDEX_NONE;
			Found.X += bIsAboutLine && Each.Issue.bIsError ? 1 : 0;
			Found.Y += bIsAboutLine && not Each.Issue.bIsError ? 1 : 0;
		}
		return Found;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAtmosphereAskTest, "RTS.WorldBuilder.AtmosphereAsks",
	WorldBuilderAtmosphereTestsPrivate::Flags)

bool FWorldBuilderAtmosphereAskTest::RunTest(const FString&)
{
	using namespace WorldBuilderAtmosphereTestsPrivate;
	FSupplyWorld World;
	FWorldBuilderStatement Low = MakeStatement(EKind::ResourcesAreLow, RegionKey);
	Low.Percent = 40;
	const FWorldBuilderStatement Empty = MakeStatement(EKind::ResourcesAreUsedUp, RegionKey);
	World.Resources = 40.f;
	TestFalse(TEXT("Exactly 40 percent is not less"), GetHoldsAtStart(World, Low));
	World.Resources = 39.f;
	TestTrue(TEXT("Less than 40 percent"), GetHoldsAtStart(World, Low));
	TestFalse(TEXT("Something is left"), GetHoldsAtStart(World, Empty));
	World.Resources = 0.f;
	TestTrue(TEXT("Nothing is left"), GetHoldsAtStart(World, Empty));
	FWorldBuilderStatement Short = MakeStatement(EKind::EnergyIsShort);
	TestFalse(TEXT("Enough energy"), GetHoldsAtStart(World, Short));
	World.bIsShort = true;
	TestTrue(TEXT("Not enough energy"), GetHoldsAtStart(World, Short));
	Short.bIsNegated = true;
	TestFalse(TEXT("The opposite"), GetHoldsAtStart(World, Short));

	const TArray<bool> Looks = {false, true, true, false, true};
	const TArray<int32> OnEachChange = {0, 1, 1, 1, 2};
	Low.Kind = EKind::ResourcesRunLow;
	TestTrue(TEXT("Resources run low"), OnEachChange == WatchLooks(Low, Looks,
	         [](FSupplyWorld& Watched, const bool bNow) { Watched.Resources = bNow ? 10.f : 90.f; }));
	TestTrue(TEXT("Resources are used up"), OnEachChange == WatchLooks(MakeStatement(EKind::ResourcesUsedUp, RegionKey), Looks,
	         [](FSupplyWorld& Watched, const bool bNow) { Watched.Resources = bNow ? 0.f : 90.f; }));
	TestTrue(TEXT("Energy runs short"), OnEachChange == WatchLooks(MakeStatement(EKind::EnergyRunsShort), Looks,
	         [](FSupplyWorld& Watched, const bool bNow) { Watched.bIsShort = bNow; }));
	const TArray<int32> OnEachVehicle = {0, 1, 2, 2, 3};
	TestTrue(TEXT("Each vehicle that is dug out"), OnEachVehicle == WatchLooks(MakeStatement(EKind::VehicleDugOut, RegionKey), Looks,
	         [](FSupplyWorld& Watched, const bool bNow) { Watched.DugOut += bNow ? 1 : 0; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAtmosphereRunTest, "RTS.WorldBuilder.AtmosphereRuns",
	WorldBuilderAtmosphereTestsPrivate::Flags)

bool FWorldBuilderAtmosphereRunTest::RunTest(const FString&)
{
	using namespace WorldBuilderAtmosphereTestsPrivate;
	TArray<FWorldBuilderStatement> Actions;
	for (const FWorldBuilderStatementInfo& Info : ListNew())
	{
		if (Info.Role == EWorldBuilderStatementRole::Action)
		{
			Actions.Add(MakeUnusual(Info));
		}
	}
	constexpr int32 NewActions = 15;
	TestEqual(TEXT("Every new action"), Actions.Num(), NewActions);
	FSupplyWorld World;
	FWorldBuilderTriggerRunner Runner({MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, Actions)}, World, Seed);
	Runner.Advance(LookSeconds);
	TestTrue(TEXT("The match gets each of them as it stands in the map"), World.Done == Actions);

	for (const EKind Kind : {EKind::PlayAmbience, EKind::StopAmbience, EKind::BattleMusic, EKind::ChangeLight, EKind::TurnLightsOn,
	                         EKind::TurnLightsOff, EKind::ShowFog, EKind::RemoveFog})
	{
		TestTrue(TEXT("Who comes later sees or hears it too"), WorldBuilderTriggerEffects::GetIsShown(Kind)
		         && WorldBuilderTriggerEffects::GetStaysVisible(Kind));
	}
	for (const EKind Kind : {EKind::ShowExplosion, EKind::ShakeCamera, EKind::ShowFire, EKind::HoldCamera})
	{
		TestTrue(TEXT("Only for who is there"), WorldBuilderTriggerEffects::GetIsShown(Kind)
		         && not WorldBuilderTriggerEffects::GetStaysVisible(Kind));
	}
	for (const EKind Kind : {EKind::PromoteTarget, EKind::RepairTarget, EKind::StopTarget})
	{
		TestFalse(TEXT("The host does it"), WorldBuilderTriggerEffects::GetIsShown(Kind));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAtmosphereFileTest, "RTS.WorldBuilder.AtmosphereFile",
	WorldBuilderAtmosphereTestsPrivate::Flags)

bool FWorldBuilderAtmosphereFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderAtmosphereTestsPrivate;
	constexpr float FarTooMuch = 1.0e6f;
	for (const FWorldBuilderStatementInfo& Info : ListNew())
	{
		const FString Name = Info.Name.ToString();
		FWorldBuilderMission Mission = MakeMissionWith(Info.Role, MakeUnusual(Info));
		FWorldBuilderMission Loaded;
		TestTrue(Name + TEXT(" comes back with every value"), ReadAgain(Mission, Loaded) && Loaded.Triggers == Mission.Triggers);
		TestTrue(Name + TEXT(" is not for older games"), WorldBuilderTriggers::GetNeedsNewestGame(Mission));
		for (const float Odd : {FarTooMuch, -FarTooMuch})
		{
			FWorldBuilderStatement Statement = MakeStatement(Info.Kind);
			const TArray<FWorldBuilderFieldInfo> Numbers = Info.Fields.FilterByPredicate([](const FWorldBuilderFieldInfo& Field)
			{
				return WorldBuilderFields::GetType(Field.Field) == EType::Number;
			});
			for (const FWorldBuilderFieldInfo& Field : Numbers)
			{
				Statement.SetNumber(Field.Field, Odd);
			}
			Mission = MakeMissionWith(Info.Role, Statement);
			const bool bIsRead = ReadAgain(Mission, Loaded) && Loaded.Triggers.Num() == 1;
			TestTrue(Name + TEXT(" with odd numbers is no reason to refuse a map"), bIsRead);
			for (int32 Index = 0; bIsRead && Index < Numbers.Num(); ++Index)
			{
				const float Kept = Loaded.Triggers[0].GetStatements(Info.Role)[0].GetNumber(Numbers[Index].Field);
				TestTrue(FString::Printf(TEXT("%s: %f is in its limits"), *Name, Kept), Kept >= Numbers[Index].Min && Kept <= Numbers[Index].Max);
			}
		}
	}

	FWorldBuilderStatement Hold = MakeStatement(EKind::HoldCamera);
	Hold.Seconds = std::numeric_limits<float>::infinity();
	FWorldBuilderStatement Light = MakeStatement(EKind::ChangeLight);
	Light.Seconds = std::numeric_limits<float>::quiet_NaN();
	FWorldBuilderStatement Sounds = MakeStatement(EKind::PlayAmbience);
	// No choice of the player, so only a changed file has it.
	Sounds.Ambience = EWorldBuilderAmbience::None;
	FWorldBuilderMission Mission = MakeSmallMission();
	Mission.Triggers = {MakeTrigger(1, {}, {Hold, Light, Sounds})};
	FWorldBuilderMission Loaded;
	if (not TestTrue(TEXT("Odd values are read"), ReadAgain(Mission, Loaded) && Loaded.Triggers.Num() == 1))
	{
		return false;
	}
	const TArray<FWorldBuilderStatement>& Actions = Loaded.Triggers[0].Actions;
	TestTrue(TEXT("Nobody holds the camera for ever"), Actions[0].Seconds > 0.f && Actions[0].Seconds <= WorldBuilderTriggerLimits::MaxHoldSeconds);
	TestTrue(TEXT("The light needs a real time"), FMath::IsFinite(Actions[1].Seconds) && Actions[1].Seconds > 0.f);
	TestTrue(TEXT("The sounds are some that the game has"), Actions[2].Ambience == EWorldBuilderAmbience::Desert);

	FWorldBuilderStatement Strike = MakeStatement(EKind::CallStrike, RegionKey);
	Strike.Strike = EWorldBuilderStrike::FreezeStrike;
	Mission = MakeMissionWith(EWorldBuilderStatementRole::Action, Strike);
	TestTrue(TEXT("The freeze strike is not for older games"), WorldBuilderTriggers::GetNeedsNewestGame(Mission));
	Mission.Triggers[0].Actions[0].Strike = EWorldBuilderStrike::Barrage;
	TestFalse(TEXT("The barrage is"), WorldBuilderTriggers::GetNeedsNewestGame(Mission));
	Mission.Triggers[0].Actions[0].Strike = EWorldBuilderStrike::FreezeStrike;
	TestTrue(TEXT("It comes back"), ReadAgain(Mission, Loaded) && Loaded.Triggers == Mission.Triggers);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAtmosphereMapTest, "RTS.WorldBuilder.AtmosphereMap",
	WorldBuilderAtmosphereTestsPrivate::Flags)

bool FWorldBuilderAtmosphereMapTest::RunTest(const FString&)
{
	using namespace WorldBuilderAtmosphereTestsPrivate;
	constexpr bool bIsAway = true;
	const FVector2D Beside(2000.0, 0.0);
	const TSharedRef<FWorldBuilderDocument> Plain = MakeEmptyMap();
	AddLampAt(*Plain, FVector2D::ZeroVector, not bIsAway);
	AddFogAt(*Plain, FVector2D::ZeroVector, not bIsAway);
	TestEqual(TEXT("A map with everything on is for older games too"), ReadFileVersion(Plain->ToBytes()), OldVersion);
	const TSharedPtr<FWorldBuilderDocument> Old = WriteAndRead(*Plain);
	if (not TestTrue(TEXT("It is read again"), Old.IsValid() && Old->Lamps.Num() == 1 && Old->Fog.Num() == 1))
	{
		return false;
	}
	TestTrue(TEXT("Its lights are on and its fog is there"), not Old->Lamps[0].bIsOffAtStart && not Old->Fog[0].bIsHiddenAtStart);
	TestTrue(TEXT("It is silent"), Old->Ambience == EWorldBuilderAmbience::None);

	const auto TestNewMap = [this](const TCHAR* const What, const TFunctionRef<void(FWorldBuilderDocument&)> Change)
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeEmptyMap();
		Change(*Map);
		TestEqual(What, ReadFileVersion(Map->ToBytes()), NewVersion);
	};
	TestNewMap(TEXT("Sounds"), [](FWorldBuilderDocument& Map) { Map.Ambience = EWorldBuilderAmbience::Horror; });
	TestNewMap(TEXT("A light that is off"), [](FWorldBuilderDocument& Map) { AddLampAt(Map, FVector2D::ZeroVector, bIsAway); });
	TestNewMap(TEXT("Hidden fog"), [](FWorldBuilderDocument& Map) { AddFogAt(Map, FVector2D::ZeroVector, bIsAway); });

	Plain->Ambience = EWorldBuilderAmbience::Greenhouse;
	AddLampAt(*Plain, Beside, bIsAway);
	AddFogAt(*Plain, Beside, bIsAway);
	const TSharedPtr<FWorldBuilderDocument> New = WriteAndRead(*Plain);
	if (not TestTrue(TEXT("The new map is read again"), New.IsValid() && New->Lamps.Num() == 2 && New->Fog.Num() == 2))
	{
		return false;
	}
	TestTrue(TEXT("Its sounds"), New->Ambience == EWorldBuilderAmbience::Greenhouse);
	TestTrue(TEXT("Only the second light is off"), not New->Lamps[0].bIsOffAtStart && New->Lamps[1].bIsOffAtStart);
	TestTrue(TEXT("Only the second fog is hidden"), not New->Fog[0].bIsHiddenAtStart && New->Fog[1].bIsHiddenAtStart);
	Plain->Ambience = static_cast<EWorldBuilderAmbience>(200);
	TestFalse(TEXT("A file with unknown sounds is refused"), WriteAndRead(*Plain).IsValid());

	FWorldBuilderEdit Edit;
	Edit.AmbienceBefore = EWorldBuilderAmbience::None;
	Edit.AmbienceAfter = EWorldBuilderAmbience::Desert;
	TestFalse(TEXT("New sounds are a change"), Edit.GetIsEmpty());
	Plain->Ambience = EWorldBuilderAmbience::Desert;
	FWorldBuilderHistory History;
	History.Add(MoveTemp(Edit));
	TestTrue(TEXT("Undo makes it silent"), History.Undo(*Plain, Plain->Terrain) && Plain->Ambience == EWorldBuilderAmbience::None);
	TestTrue(TEXT("Redo brings them back"), History.Redo(*Plain, Plain->Terrain) && Plain->Ambience == EWorldBuilderAmbience::Desert);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAtmosphereCheckTest, "RTS.WorldBuilder.AtmosphereCheck",
	WorldBuilderAtmosphereTestsPrivate::Flags)

bool FWorldBuilderAtmosphereCheckTest::RunTest(const FString&)
{
	using namespace WorldBuilderAtmosphereTestsPrivate;
	constexpr bool bIsAway = true;
	const FName Crystals(TEXT("test_crystals"));
	const TSharedRef<FWorldBuilderDocument> Document = MakeEmptyMap();
	Document->Mission = MakeSmallMission();
	UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderCatalogEntry& Entry = Catalog->Entries.AddDefaulted_GetRef();
	Entry.Id = Crystals;
	Entry.Category = EWorldBuilderCategory::Resources;
	const TArray<EKind> AboutFields = {EKind::ResourcesUsedUp, EKind::ResourcesRunLow, EKind::ResourcesAreUsedUp, EKind::ResourcesAreLow};
	const TArray<EKind> AboutLooks = {EKind::TurnLightsOn, EKind::TurnLightsOff, EKind::ShowFog, EKind::RemoveFog};
	const auto TestAll = [&](const TCHAR* const What, const TArray<EKind>& Kinds, const FIntPoint& Expected)
	{
		for (const EKind Kind : Kinds)
		{
			const FIntPoint Found = JudgeLine(*Document, *Catalog, Kind, RegionKey);
			TestTrue(FString::Printf(TEXT("%s, %d: %d errors, %d advice"), What, static_cast<int32>(Kind), Found.X, Found.Y), Found == Expected);
		}
	};
	TestAll(TEXT("No resources in the region"), AboutFields, FIntPoint(1, 0));
	TestAll(TEXT("No buried vehicle in the region"), {EKind::VehicleDugOut}, FIntPoint(1, 0));
	TestAll(TEXT("No lights or fog in the region"), AboutLooks, FIntPoint(0, 1));
	for (const FName Id : {Crystals, FName(TEXT("buried_stug"))})
	{
		FWorldBuilderObject& Object = Document->Objects.AddDefaulted_GetRef();
		Object.CatalogId = Id;
		Object.Position = RegionPlace;
	}
	AddLampAt(*Document, RegionPlace, bIsAway);
	AddFogAt(*Document, RegionPlace, bIsAway);
	TestAll(TEXT("Resources in the region"), AboutFields, FIntPoint::ZeroValue);
	TestAll(TEXT("A buried vehicle in the region"), {EKind::VehicleDugOut}, FIntPoint::ZeroValue);
	TestAll(TEXT("Lights and fog in the region"), AboutLooks, FIntPoint::ZeroValue);
	for (const EKind Kind : {EKind::PromoteTarget, EKind::RepairTarget, EKind::StopTarget})
	{
		TestTrue(TEXT("Somebody has to be named"), JudgeLine(*Document, *Catalog, Kind, INDEX_NONE) == FIntPoint(1, 0));
		TestTrue(TEXT("A force"), JudgeLine(*Document, *Catalog, Kind, ForceKey) == FIntPoint::ZeroValue);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAtmosphereLightTest, "RTS.WorldBuilder.AtmosphereLight",
	WorldBuilderAtmosphereTestsPrivate::Flags)

bool FWorldBuilderAtmosphereLightTest::RunTest(const FString&)
{
	using namespace WorldBuilderAtmosphereTestsPrivate;
	constexpr float Close = 0.01f;
	constexpr float Half = 0.5f;
	FWorldBuilderLighting From;
	From.SunYaw = 350.f;
	From.SunHeight = 60.f;
	From.SunBrightness = 1.f;
	From.FogDensity = 0.f;
	FWorldBuilderLighting To;
	To.bIsCustom = true;
	To.SunYaw = 30.f;
	To.SunHeight = 20.f;
	To.SunBrightness = 0.5f;
	To.FogDensity = 4.f;
	const FWorldBuilderLighting Middle = FWorldBuilderMapLook::Blend(From, To, Half);
	TestTrue(TEXT("The sun passes north, not south"), FMath::IsNearlyEqual(Middle.SunYaw, 10.f, Close));
	TestTrue(TEXT("The rest is halfway"), FMath::IsNearlyEqual(Middle.SunHeight, 40.f, Close)
	         && FMath::IsNearlyEqual(Middle.SunBrightness, 0.75f, Close) && FMath::IsNearlyEqual(Middle.FogDensity, 2.f, Close));
	TestTrue(TEXT("The light of the landscape does not come back in between"), Middle.bIsCustom);
	const FWorldBuilderLighting Back = FWorldBuilderMapLook::Blend(To, From, Half);
	TestTrue(TEXT("The same way back"), FMath::IsNearlyEqual(Back.SunYaw, 10.f, Close));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAtmosphereEditTest, "RTS.WorldBuilder.AtmosphereEdit",
	WorldBuilderAtmosphereTestsPrivate::Flags)

bool FWorldBuilderAtmosphereEditTest::RunTest(const FString&)
{
	using namespace WorldBuilderAtmosphereTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeEmptyMap();
	Document->Mission = MakeSmallMission();
	const UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderHistory History;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Document, Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
	FWorldBuilderTriggerEditor& Commands = Editor.GetTriggers();
	Commands.AddTrigger();
	const TArray<FWorldBuilderStatementInfo> Kinds = ListNew();
	TestEqual(TEXT("All of them"), Kinds.Num(), static_cast<int32>(Last) - static_cast<int32>(First) + 1);
	for (const FWorldBuilderStatementInfo& Info : Kinds)
	{
		const FString Name = Info.Name.ToString();
		if (not TestTrue(Name + TEXT(" can be added"), Commands.AddStatement(Info.Kind) && Commands.GetStatement()->Kind == Info.Kind))
		{
			continue;
		}
		TestFalse(Name + TEXT(" is found by other words"), WorldBuilderStatements::GetSearchWords(Info.Kind).IsEmpty());
		const FString Line = WorldBuilderStatementTexts::GetSentence(*Document, Catalog, *Commands.GetStatement()).ToString();
		TestTrue(Line + TEXT(" has all its values"), not Line.IsEmpty() && not Line.Contains(TEXT("{")));
		FWorldBuilderStatement Added = *Commands.GetStatement();
		WorldBuilderStatements::ForEachKey(Added, [this, &Name](EField, const int32& Key)
		{
			TestTrue(Name + TEXT(" starts with something of the map"), Key != INDEX_NONE);
		});
	}
	return true;
}

#endif
