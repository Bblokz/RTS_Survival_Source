// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 11, maps between the released game and this one. The released game writes version 7 of the file. Its maps must open here
// as they were made, and a map that this game writes as version 7 or lower must hold nothing that the released game does not know.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "RTS_Survival/GameUI/Portrait/RTSPortraitTypes.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderBlocks.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "Serialization/MemoryReader.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack11OldGamePrivate
{
	using EKind = EWorldBuilderStatementKind;
	using EField = EWorldBuilderField;
	using ERole = EWorldBuilderStatementRole;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 IntSize = static_cast<int32>(sizeof(int32));
	constexpr int32 ReleasedVersion = 7;
	constexpr uint32 Magic = 0x4D425752;

	/** Writes values as they stand in a file, without anything of the builder. */
	struct FBytes
	{
		TArray<uint8> Bytes;

		template <typename ValueType>
		FBytes& Put(const ValueType Value)
		{
			Bytes.Append(reinterpret_cast<const uint8*>(&Value), static_cast<int32>(sizeof(Value)));
			return *this;
		}

		FBytes& Byte(const uint8 Value) { return Put(Value); }
		FBytes& Int(const int32 Value) { return Put(Value); }
		FBytes& Yes() { return Int(1); }
		FBytes& No() { return Int(0); }

		FBytes& Floats(const std::initializer_list<float> Values)
		{
			for (const float Value : Values)
			{
				Put(Value);
			}
			return *this;
		}

		/** Only plain letters. */
		FBytes& Text(const ANSICHAR* const Letters)
		{
			const int32 Length = FCStringAnsi::Strlen(Letters);
			Int(Length);
			Bytes.Append(reinterpret_cast<const uint8*>(Letters), Length);
			return *this;
		}

		FBytes& Section(const uint8 Id, const FBytes& Inside)
		{
			Byte(Id).Int(Inside.Bytes.Num());
			Bytes.Append(Inside.Bytes);
			return *this;
		}
	};

	/** Two forces and two objectives; the keys are 6 and 7, and 5 is the building that stands before the sections. */
	FBytes MakeMissionSection()
	{
		FBytes Out;
		Out.Int(2);
		Out.Int(6).Byte(0).Floats({3000.f, 4000.f, 45.f, 2.f}).Int(1).Floats({3.f}).Yes().No().Int(0);
		Out.Int(1).Text("WBAttack11_Tank").Int(3);
		Out.Int(7).Byte(2).Floats({5000.f, 0.f, 0.f, 4.f}).Int(3).Floats({2.5f}).No().No().Int(1).Floats({0.f, 1000.f});
		Out.Int(1).Text("WBAttack11_Tank").Int(2);
		Out.Int(2);
		Out.Text("Take the mill").Int(2).Int(5).Int(6);
		Out.Text("Hold the ford").Int(0);
		return Out;
	}

	/** Two points with the keys 8 and 9; the second stop of the forces goes to the first of them. */
	void AddPointSections(FBytes& Out)
	{
		FBytes Points;
		Points.Int(2).Int(8).Text("Ford").Floats({2000.f, 2500.f}).Int(9).Text("Hill").Floats({-2000.f, 500.f});
		Points.Int(-1).Int(-1).Int(8);
		Out.Section(3, Points);
		Out.Section(4, FBytes().Byte(1).Floats({600.f, 600.f}).Byte(0).Floats({0.f, 0.f}));
		Out.Section(5, FBytes().Byte(0).Int(-1).Floats({0.f}).Byte(3).Int(8).Floats({2.f}));
		Out.Section(6, FBytes().Byte(2).Byte(0));
	}

	/** One trigger with two events, a condition and three actions; a statement is its kind, on, not, and its numbered values. */
	FBytes MakeTriggerSection()
	{
		FBytes Out;
		Out.Byte(1).Int(1).Int(1).Text("Town").Int(1);
		Out.Int(3).Text("Alarm").Text("For the ford").Int(1).Yes().Yes().Yes().Floats({15.f}).No();
		Out.Int(2);
		Out.Byte(3).Yes().No().Int(2).Byte(12).Byte(3).Byte(5).Int(8);
		Out.Byte(116).Yes().No().Int(0);
		Out.Int(1);
		Out.Byte(14).Yes().Yes().Int(1).Byte(7).Int(5);
		Out.Int(3);
		Out.Byte(23).Yes().No().Int(2).Byte(16).Byte(5).Byte(18).Text("They are at the ford");
		Out.Byte(34).No().No().Int(3).Byte(12).Byte(0).Byte(13).Byte(2).Byte(4).Floats({250.f});
		Out.Byte(111).Yes().No().Int(1).Byte(2).Floats({1.f});
		return Out;
	}

	void AddLookSections(FBytes& Out)
	{
		Out.Section(9, FBytes().Int(1).Int(10).Byte(3).Floats({600.f}).Int(2).Floats({0.f, 0.f, 4000.f, 4000.f}));
		FBytes Shots;
		Shots.Int(2);
		Shots.Floats({0.f, 0.f, 30.f, -55.f, 7000.f, 1000.f, 0.f, 60.f, -60.f, 8000.f, 4.f}).Text("The ford");
		Shots.Floats({0.f, 0.f, 30.f, -55.f, 7000.f, 1000.f, 0.f, 60.f, -60.f, 8000.f, 6.f}).Text("");
		Out.Section(10, Shots);
		Out.Section(22, FBytes().Int(2).Int(0).Int(1));
		Out.Section(11, FBytes().No().No());
		Out.Section(12, FBytes().Int(1).Byte(5).No());
		Out.Section(15, FBytes().Int(1).Yes().Floats({10.f, -5.f, 1.5f, 1.f, 1.f}));
		Out.Section(13, FBytes().Int(1).Int(11).Floats({500.f, 600.f, 3000.f, 4000.f, 20.f, 0.5f, 0.25f, 0.125f, 700.f, 0.5f, 1.f, 0.f,
			0.5f, 4000.f, 100.f, 90.f, 0.5f}));
		Out.Section(16, FBytes().Int(1).Int(12).Floats({700.f, 800.f}).Byte(1).Byte(2).Floats({30.f, 1.f, 0.5f, 0.25f, 2.f, 1500.f, 600.f,
			40.f, 50.f}));
		Out.Section(21, FBytes().Byte(2).Int(1).Yes().Int(1).No());
	}

	/** The packed part of a map without a terrain, as the released game writes it. */
	FBytes MakeBody()
	{
		FBytes Out;
		Out.Int(0);
		Out.Yes().Floats({120.f, 30.f, 1.5f, 2.f});
		Out.Int(1).Int(5).Text("WBAttack11_Mill").Floats({1000.f, -2000.f, 50.f, 90.f, 2.f});
		FBytes Sections;
		Sections.Section(1, MakeMissionSection());
		Sections.Section(2, FBytes().No().Byte(2).Byte(1).Yes().Floats({5.f, 1.5f}).Int(20));
		AddPointSections(Sections);
		Sections.Section(7, FBytes().Yes().Int(900).Int(300).Int(50).Byte(5));
		Sections.Section(20, FBytes().Byte(1).Int(1).Int(4).Text("Tanks lost").Int(-3));
		Sections.Section(14, MakeTriggerSection());
		Sections.Section(18, FBytes().Byte(1).Int(2).Text("All of it").No().Text("").Yes().Int(0));
		Sections.Section(19, FBytes().Byte(1).No());
		AddLookSections(Sections);
		constexpr int32 SectionCount = 20;
		Out.Int(SectionCount);
		Out.Bytes.Append(Sections.Bytes);
		return Out;
	}

	TArray<uint8> MakeReleasedFile()
	{
		constexpr uint8 Mission = 1;
		const TArray<uint8> Body = MakeBody().Bytes;
		const uint8 Rules[] = {Mission, 1, 0};
		FBytes File;
		File.Put(Magic).Int(ReleasedVersion);
		File.Put(FGuid(1, 2, 3, 4)).Text("Ford and mill").Text("Of the released game").Text("WBAttack11_Highlands");
		File.Int(WorldBuilderLimits::SmallMapComponents).Put(FDateTime(2026, 12, 24).GetTicks());
		File.Int(1).Floats({-9000.f, 8000.f, 180.f}).Int(0).Yes().No().Byte(Mission);
		File.Int(Body.Num()).Put(FCrc::MemCrc32(Body.GetData(), Body.Num(), FCrc::MemCrc32(Rules, static_cast<int32>(sizeof(Rules)))));
		int32 PackedSize = FCompression::CompressMemoryBound(NAME_Zlib, Body.Num());
		TArray<uint8> Packed;
		Packed.SetNumUninitialized(PackedSize);
		if (not FCompression::CompressMemory(NAME_Zlib, Packed.GetData(), PackedSize, Body.GetData(), Body.Num()))
		{
			return {};
		}
		File.Int(PackedSize);
		File.Bytes.Append(Packed.GetData(), PackedSize);
		return File.Bytes;
	}

	/** Names in a file are only found when the game has them already; the catalog does that in the game. */
	void MakeNames()
	{
		static const FName Names[] = {FName(TEXT("WBAttack11_Highlands")), FName(TEXT("WBAttack11_Mill")), FName(TEXT("WBAttack11_Tank"))};
		(void)Names;
	}

	void CheckForces(FAutomationTestBase& Test, const FWorldBuilderDocument& Map)
	{
		const FWorldBuilderMission& Mission = Map.Mission;
		const bool bHasAll = Map.Objects.Num() == 1 && Mission.Groups.Num() == 2 && Mission.Objectives.Num() == 2 && Mission.Points.Num() == 2;
		if (not Test.TestTrue(TEXT("The map has its building, 2 forces, 2 objectives and 2 points"), bHasAll))
		{
			return;
		}
		const FWorldBuilderObject& Mill = Map.Objects[0];
		Test.TestTrue(TEXT("The building is a tilted mill of the enemy"), Mill.CatalogId == TEXT("WBAttack11_Mill") && Mill.Scale == 2.f
			&& Mill.Pitch == 10.f && Mill.Roll == -5.f && Mill.Stretch.X == 1.5 && Mill.Owner == EWorldBuilderOwner::Enemy);
		const FWorldBuilderGroup& Guard = Mission.Groups[0];
		const FWorldBuilderGroup& Wave = Mission.Groups[1];
		Test.TestTrue(TEXT("The first force is a guard of 3 tanks that comes from the level Hard on"), Guard.Type == EWorldBuilderGroupType::Guard
			&& Guard.GetUnitCount() == 3 && Guard.MinDifficulty == ERTSGameDifficulty::Hard && Guard.Yaw == 45.f);
		const bool bGoesToFord = Wave.Route.Num() == 1 && Wave.Route[0].PointKey == Mission.Points[0].Key
			&& Wave.Route[0].Position == Mission.Points[0].Position;
		Test.TestTrue(TEXT("The second force is a wave after 4 minutes, 3 times, by way of the ford"), bGoesToFord
			&& Wave.Type == EWorldBuilderGroupType::AttackWave && Wave.FirstMinutes == 4.f && Wave.Repeats == 3 && not Wave.bGoToPlayerBase);
		const FWorldBuilderObjective& Raid = Mission.Objectives[0];
		const FWorldBuilderObjective& Hold = Mission.Objectives[1];
		Test.TestTrue(TEXT("The first objective is to destroy the mill and the guard"), Raid.Kind == EWorldBuilderObjectiveKind::Destroy
			&& Raid.Targets == TArray<int32>({Mill.Key, Guard.Key}) && Raid.Description == TEXT("All of it") && not Raid.bIsBonus);
		Test.TestTrue(TEXT("The second objective is a bonus: hold the ford for 2 minutes"), Hold.Kind == EWorldBuilderObjectiveKind::Hold
			&& Hold.PointKey == Mission.Points[0].Key && Hold.Minutes == 2.f && Hold.bIsBonus);
		Test.TestTrue(TEXT("The ford is a circle of 6 m and the hill is a point"), Mission.Points[1].Shape == EWorldBuilderRegionShape::None
			&& Mission.Points[0].Shape == EWorldBuilderRegionShape::Circle && Mission.Points[0].HalfSize.X == 600.0);
	}

	void CheckTrigger(FAutomationTestBase& Test, const FWorldBuilderDocument& Map)
	{
		const FWorldBuilderMission& Mission = Map.Mission;
		const bool bHasAll = Mission.Triggers.Num() == 1 && Mission.Triggers[0].Events.Num() == 2 && Mission.Triggers[0].Conditions.Num() == 1
			&& Mission.Triggers[0].Actions.Num() == 3 && Mission.Points.Num() == 2 && Map.Objects.Num() == 1;
		if (not Test.TestTrue(TEXT("The trigger has 2 events, a condition and 3 actions"), bHasAll))
		{
			return;
		}
		const FWorldBuilderTrigger& Alarm = Mission.Triggers[0];
		Test.TestTrue(TEXT("\"Alarm\" is in its folder, may happen again without an end after 15 seconds and needs one condition"),
			Alarm.Name == TEXT("Alarm") && Alarm.FolderId == 1 && Alarm.MaxRuns == WorldBuilderTriggerLimits::NoMaxRuns
			&& Alarm.PauseSeconds == 15.f && not Alarm.bNeedsAllConditions);
		const FWorldBuilderStatement& Enters = Alarm.Events[0];
		Test.TestTrue(TEXT("Its first event: units of the enemy enter the ford"), Enters.Kind == EKind::UnitsEnter
			&& Enters.Side == EWorldBuilderTriggerSide::Enemy && Enters.PointKey == Mission.Points[0].Key);
		Test.TestTrue(TEXT("Its second event: a capture building is taken"), Alarm.Events[1].Kind == EKind::CaptureTaken);
		const FWorldBuilderStatement& Alive = Alarm.Conditions[0];
		Test.TestTrue(TEXT("Its condition: the mill is not there any more"), Alive.Kind == EKind::TargetIsAlive && Alive.bIsNegated
			&& Alive.TargetKey == Map.Objects[0].Key);
		const FWorldBuilderStatement& Message = Alarm.Actions[0];
		Test.TestTrue(TEXT("Its first action: the scavengers say something"), Message.Kind == EKind::ShowMessage
			&& Message.Speaker == ERTSPortraitTypes::GermanScavengers && Message.Text == TEXT("They are at the ford"));
		const FWorldBuilderStatement& Gift = Alarm.Actions[1];
		Test.TestTrue(TEXT("Its second action, turned off: 250 vehicle parts"), Gift.Kind == EKind::GiveResource && not Gift.bIsEnabled
			&& Gift.Resource == EWorldBuilderTriggerResource::VehicleParts && Gift.Amount == 250);
		const FWorldBuilderStatement& Film = Alarm.Actions[2];
		Test.TestTrue(TEXT("Its third action: fly the camera, flight 1"), Film.Kind == EKind::FlyCamera && Film.Number == 1);
	}

	void CheckRules(FAutomationTestBase& Test, const FWorldBuilderDocument& Map)
	{
		const FWorldBuilderEnemyAI& Enemy = Map.Mission.EnemyAI;
		Test.TestTrue(TEXT("The enemy is Soviet, defensive, of Forge and quiet for 5 minutes, with 20 units at most"),
			Enemy.Faction == EWorldBuilderEnemyFaction::Soviet && Enemy.Personality == ESkirmishPersonality::Defensive && Enemy.bIsForge
			&& Enemy.BuildFocus == ESkirmishBuildFocus::InfantryAndArmoredCars && Enemy.QuietMinutes == 5.f && Enemy.ArmyLimit == 20);
		const FWorldBuilderPlayerRules& Rules = Map.Mission.PlayerRules;
		Test.TestTrue(TEXT("The player has 900, 300 and 50 to begin with, and no infantry and armored cars"), Rules.bSetsResources
			&& Rules.Radixite == 900 && Rules.Metal == 300 && Rules.VehicleParts == 50 && Rules.GetIsBlocked(EWorldBuilderUnitKind::Infantry)
			&& Rules.GetIsBlocked(EWorldBuilderUnitKind::ArmoredCars) && not Rules.GetIsBlocked(EWorldBuilderUnitKind::TeamWeapons));
		Test.TestFalse(TEXT("The match has no limit of units"), Map.Mission.MatchRules.bHasUnitLimit);
		const TArray<FWorldBuilderVariable>& Variables = Map.Mission.Variables;
		Test.TestTrue(TEXT("The variable is a number that starts with -3"), Variables.Num() == 1 && Variables[0].Name == TEXT("Tanks lost")
			&& Variables[0].Start == -3 && Variables[0].Type == EWorldBuilderVariableType::Number);
		const bool bHasLook = Map.Roads.Num() == 1 && Map.Lamps.Num() == 1 && Map.Fog.Num() == 1 && Map.Mission.Shots.Num() == 2;
		if (Test.TestTrue(TEXT("The map has a road, a light, a square of fog and 2 shots"), bHasLook))
		{
			Test.TestTrue(TEXT("The road is of gravel"), Map.Roads[0].Kind == EWorldBuilderRoadKind::Gravel && Map.Roads[0].WidthCm == 600.f);
			Test.TestTrue(TEXT("The light is a pulsing spot that is off at the start"), Map.Lamps[0].Look.Shape == EWorldBuilderLampShape::Spot
				&& Map.Lamps[0].Look.Rhythm == EWorldBuilderLampRhythm::Pulse && Map.Lamps[0].bIsOffAtStart);
			Test.TestTrue(TEXT("The fog shows from the start, 30 by 40 m"), not Map.Fog[0].bIsHiddenAtStart && Map.Fog[0].SizeCm.Y == 4000.0);
			Test.TestTrue(TEXT("The second shot is of flight 1"), Map.Mission.Shots[0].Flight == 0 && Map.Mission.Shots[1].Flight == 1);
		}
		Test.TestTrue(TEXT("The sun is low and there are the sounds of a ruined city"), Map.Lighting.bIsCustom && Map.Lighting.SunHeight == 30.f
			&& Map.Ambience == EWorldBuilderAmbience::RuinedCity);
	}

	/** The released game, as far as it reads the triggers of a map: what it does not know makes it refuse the whole file. */
	class FReleasedGame
	{
	public:
		/** @return Why the released game refuses this section or reads something else in it; empty when it is fine. */
		static FString FindProblem(const TArray<uint8>& Section)
		{
			FReleasedGame Game(Section);
			Game.ReadTriggers();
			if (Game.M_Problem.IsEmpty() && (Game.M_Reader.IsError() || not Game.M_Reader.AtEnd()))
			{
				return TEXT("it does not end where the released game expects it");
			}
			return Game.M_Problem;
		}

	private:
		explicit FReleasedGame(const TArray<uint8>& Section)
			: M_Reader(Section)
		{
		}

		template <typename ValueType>
		ValueType Read()
		{
			ValueType Value = ValueType();
			M_Reader << Value;
			return Value;
		}

		void ReadText()
		{
			constexpr int32 MostBytes = 1024;
			const int32 Size = Read<int32>();
			if (Size < 0 || Size > MostBytes)
			{
				M_Problem = TEXT("a text is too long");
				return;
			}
			M_Reader.Seek(FMath::Min(M_Reader.Tell() + Size, M_Reader.TotalSize()));
		}

		void ReadTriggers()
		{
			constexpr int32 MostTriggers = 30;
			constexpr int32 MostFolders = 12;
			const uint8 Layout = Read<uint8>();
			const int32 Folders = Read<int32>();
			if (Layout != 1 || Folders > MostFolders)
			{
				M_Problem = FString::Printf(TEXT("the layout is %d and there are %d folders"), Layout, Folders);
				return;
			}
			for (int32 Index = 0; Index < Folders; ++Index)
			{
				(void)Read<int32>();
				ReadText();
			}
			const int32 Triggers = Read<int32>();
			M_Problem = Triggers > MostTriggers ? FString(TEXT("there are too many triggers")) : FString();
			for (int32 Index = 0; Index < Triggers && GetGoesOn(); ++Index)
			{
				ReadTrigger();
			}
		}

		void ReadTrigger()
		{
			// Number, name, comment, folder, on, on at the start, repeats, pause, needs all.
			constexpr int32 NumbersAfterTexts = 6;
			(void)Read<int32>();
			ReadText();
			ReadText();
			for (int32 Index = 0; Index < NumbersAfterTexts; ++Index)
			{
				(void)Read<int32>();
			}
			constexpr int32 Lists = 3;
			for (int32 Index = 0; Index < Lists; ++Index)
			{
				const int32 Statements = Read<int32>();
				for (int32 Line = 0; Line < Statements && GetGoesOn(); ++Line)
				{
					ReadStatement();
				}
			}
		}

		void ReadStatement()
		{
			const uint8 Kind = Read<uint8>();
			if (Kind > static_cast<uint8>(EKind::CaptureIsHeld))
			{
				M_Problem = FString::Printf(TEXT("it has a statement with the number %d"), Kind);
				return;
			}
			(void)Read<int32>();
			(void)Read<int32>();
			const int32 Fields = Read<int32>();
			for (int32 Index = 0; Index < Fields && GetGoesOn(); ++Index)
			{
				const uint8 Field = Read<uint8>();
				if (Field > static_cast<uint8>(EField::DateText))
				{
					M_Problem = FString::Printf(TEXT("it has a field with the number %d"), Field);
					return;
				}
				ReadValue(static_cast<EField>(Field));
			}
		}

		void ReadValue(const EField Field)
		{
			switch (Field)
			{
			case EField::Text:
			case EField::DateText:
			case EField::Unit:
				ReadText();
				return;
			case EField::Bases:
				(void)Read<uint8>();
				return;
			case EField::Region:
			case EField::Place:
			case EField::Target:
			case EField::Force:
			case EField::Attackers:
			case EField::Objective:
			case EField::Trigger:
			case EField::Variable:
				ReadKey(Field);
				return;
			default:
				break;
			}
			const int32 Choices = GetChoices(Field);
			if (Choices == 0)
			{
				(void)Read<float>();
				return;
			}
			const uint8 Choice = Read<uint8>();
			M_Problem = Choice < Choices ? M_Problem : FString::Printf(TEXT("choice %d of field %d is not there"), Choice, static_cast<int32>(Field));
		}

		void ReadKey(const EField Field)
		{
			constexpr int32 HighestKey = 100000000;
			constexpr int32 Cause = 100000001;
			const int32 Key = Read<int32>();
			const bool bCanBeCause = Field == EField::Target || Field == EField::Attackers || Field == EField::Place;
			if (Key > HighestKey && not (Key == Cause && bCanBeCause))
			{
				M_Problem = FString::Printf(TEXT("field %d names something with the number %d"), static_cast<int32>(Field), Key);
			}
		}

		/** @return How many choices the field had in the released game; 0 for a field with a number. */
		static int32 GetChoices(const EField Field)
		{
			switch (Field)
			{
			case EField::Side: return 4;
			case EField::Resource: return 3;
			case EField::Compare: return 3;
			case EField::Difficulty: return 5;
			case EField::Speaker: return 17;
			case EField::Line: return 9;
			case EField::Needs: return 2;
			case EField::Strike: return 12;
			case EField::UnitKind: return 7;
			case EField::Building: return 12;
			case EField::Music: return 5;
			case EField::Icon: return 8;
			case EField::Ambience: return 5;
			case EField::Switch: return 2;
			case EField::ExplosionSize: return 4;
			case EField::FireSize: return 3;
			default: return 0;
			}
		}

		bool GetGoesOn() const { return M_Problem.IsEmpty() && not M_Reader.IsError(); }

		FMemoryReader M_Reader;
		FString M_Problem;
	};

	int32 ReadInt(const TArray<uint8>& Bytes, const int32 At)
	{
		int32 Value = INDEX_NONE;
		if (At >= 0 && At + IntSize <= Bytes.Num())
		{
			FMemory::Memcpy(&Value, &Bytes[At], sizeof(Value));
		}
		return Value;
	}

	int32 GetVersion(const TArray<uint8>& File)
	{
		return ReadInt(File, IntSize);
	}

	/** @return The triggers in a file of a map without a terrain and objects, as they stand there. */
	TArray<uint8> FindTriggers(const TArray<uint8>& File)
	{
		constexpr uint8 TriggerSection = 14;
		constexpr int32 SizesLength = 3 * IntSize;
		constexpr int32 MostBytes = 1024 * 1024;
		int32 SizesAt = 0;
		while (SizesAt + SizesLength < File.Num() && ReadInt(File, SizesAt + 2 * IntSize) != File.Num() - SizesAt - SizesLength)
		{
			++SizesAt;
		}
		TArray<uint8> Body;
		Body.SetNumUninitialized(FMath::Clamp(ReadInt(File, SizesAt), 1, MostBytes));
		const int32 PackedAt = SizesAt + SizesLength;
		if (PackedAt >= File.Num()
			|| not FCompression::UncompressMemory(NAME_Zlib, Body.GetData(), Body.Num(), &File[PackedAt], File.Num() - PackedAt))
		{
			return {};
		}
		// The count of layers, the light, the count of objects and the count of sections.
		int32 At = 8 * IntSize;
		while (At + 1 + IntSize <= Body.Num() && Body[At] != TriggerSection)
		{
			At += 1 + IntSize + FMath::Max(ReadInt(Body, At + 1), 0);
		}
		const int32 Size = ReadInt(Body, At + 1);
		return Size > 0 ? TArray<uint8>(Body.GetData() + At + 1 + IntSize, Size) : TArray<uint8>();
	}

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Map =
			FWorldBuilderDocument::MakeNew(TEXT("WBAttack11_Old"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		Map->Header.Type = EWorldBuilderMapType::Mission;
		Map->Header.Starts.AddDefaulted();
		return Map;
	}

	TSharedRef<FWorldBuilderDocument> MakeMapWith(const FWorldBuilderStatement& Statement)
	{
		using namespace WorldBuilderTriggerTestParts;
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		FWorldBuilderPoint& Region = Map->Mission.Points.AddDefaulted_GetRef();
		Region.Key = Map->TakeKey();
		Region.Shape = EWorldBuilderRegionShape::Circle;
		FWorldBuilderTrigger Trigger = MakeTrigger(1, {MakeStatement(EKind::MatchStarts)}, {});
		const ERole Role = WorldBuilderStatements::Get(Statement.Kind).Role;
		if (WorldBuilderBlocks::GetIsMark(Statement.Kind))
		{
			Trigger.Actions = WorldBuilderBlocks::MakeEmpty(EKind::IfBlock);
		}
		else
		{
			Trigger.GetStatements(Role) = {Statement};
		}
		Map->Mission.Triggers = {Trigger};
		return Map;
	}

	/** @return The statement with each of its choices in turn, and with each of the values that the match fills in. */
	TArray<FWorldBuilderStatement> ListVariants(const EKind Kind)
	{
		const FWorldBuilderStatement Usual = WorldBuilderStatements::Make(Kind);
		TArray<FWorldBuilderStatement> Variants = {Usual};
		const auto AddIfPossible = [&Variants](FWorldBuilderStatement Statement)
		{
			// As the editor does after each change.
			WorldBuilderStatements::KeepWithinLimits(Statement);
			Variants.Add(MoveTemp(Statement));
		};
		for (int32 Raw = 0; Raw < static_cast<int32>(EField::Count); ++Raw)
		{
			const EField Field = static_cast<EField>(Raw);
			if (not WorldBuilderStatements::GetCanUse(Kind, Field) && not WorldBuilderStatements::Get(Kind).FindField(Field))
			{
				continue;
			}
			for (int32 Choice = 0; Choice < WorldBuilderFields::GetChoiceCount(Field); ++Choice)
			{
				FWorldBuilderStatement Changed = Usual;
				Changed.SetChoice(Field, static_cast<uint8>(Choice));
				AddIfPossible(Changed);
			}
			const bool bIsKey = WorldBuilderFields::GetType(Field) == EWorldBuilderFieldType::Key;
			// The units of an action or a round need another line that has a number or is a loop, which only the new game knows anyway.
			for (const int32 Key : {WorldBuilderFields::JustCreated, WorldBuilderFields::Cause, WorldBuilderFields::Attacker,
				     WorldBuilderFields::GetKeyOfVariable(1)})
			{
				FWorldBuilderStatement Changed = Usual;
				if (bIsKey && WorldBuilderFields::GetIsOfMatch(Field, Key))
				{
					Changed.SetKey(Field, Key);
					AddIfPossible(Changed);
				}
			}
		}
		return Variants;
	}

	/** Checks that each name of a list still has the number that it has in the files of the released game: its place in the list. */
	template <typename EnumType>
	void CheckNumbers(FAutomationTestBase& Test, const TCHAR* const What, const std::initializer_list<EnumType> Released)
	{
		int32 Expected = 0;
		for (const EnumType Value : Released)
		{
			const int32 Real = static_cast<int32>(Value);
			if (Real != Expected)
			{
				Test.AddError(FString::Printf(TEXT("%s: what was number %d in saved maps is now number %d"), What, Expected, Real));
				return;
			}
			++Expected;
		}
	}
}

/**
 * A player made a mission with the released game and opens it here. The file in this test is written by hand with the numbers of the
 * released game, so it also shows it when a number, a list or the order of the values changes in the builder.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11ReleasedTest, "RTS.WorldBuilder.Attack11.MapOfTheReleasedGameOpens",
	WorldBuilderAttack11OldGamePrivate::Flags)

bool FWorldBuilderAttack11ReleasedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11OldGamePrivate;
	MakeNames();
	const TArray<uint8> File = MakeReleasedFile();
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Map = FWorldBuilderDocument::FromBytes(File, Error);
	const FString Reason = Error.ToString();
	if (not TestTrue(FString::Printf(TEXT("The map of the released game opens; what the player reads instead: %s"), *Reason), Map.IsValid()))
	{
		return false;
	}
	const FWorldBuilderMapHeader& Header = Map->Header;
	TestTrue(TEXT("Its name, landscape, kind and start are right"), Header.Name == TEXT("Ford and mill") && Header.Starts.Num() == 1
		&& Header.LandscapeId == TEXT("WBAttack11_Highlands") && Header.Type == EWorldBuilderMapType::Mission && Header.Starts[0].Yaw == 180.f);
	TestTrue(TEXT("It can still be played"), Header.bIsPlayable);
	CheckForces(*this, *Map);
	CheckTrigger(*this, *Map);
	CheckRules(*this, *Map);
	const int32 Version = GetVersion(Map->ToBytes());
	TestTrue(FString::Printf(TEXT("Saved here without a change, a friend with the released game (version 7) can open it; it has %d"), Version),
	         Version <= ReleasedVersion);
	return true;
}

/**
 * A friend still has the released game. The builder gives a map the oldest version that fits, so that the friend can open it. Then
 * nothing in it may be unknown there: the friend would read "This map file is damaged", or the line would do something else.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11FriendTest, "RTS.WorldBuilder.Attack11.ReleasedGameKnowsWhatItGets",
	WorldBuilderAttack11OldGamePrivate::Flags)

bool FWorldBuilderAttack11FriendTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11OldGamePrivate;
	int32 ForOldGame = 0;
	int32 ForNewGame = 0;
	for (int32 Raw = 0; Raw < static_cast<int32>(EKind::Count); ++Raw)
	{
		const EKind Kind = static_cast<EKind>(Raw);
		if (WorldBuilderStatements::Get(Kind).Role == ERole::Number || (Raw >= static_cast<int32>(EKind::SetSwitchVariable)
			&& WorldBuilderBlocks::GetIsMark(Kind)))
		{
			// These stand inside others and need the newest version by themselves.
			continue;
		}
		for (const FWorldBuilderStatement& Statement : ListVariants(Kind))
		{
			const TArray<uint8> File = MakeMapWith(Statement)->ToBytes();
			const bool bIsForOldGame = GetVersion(File) <= ReleasedVersion;
			ForOldGame += bIsForOldGame ? 1 : 0;
			ForNewGame += bIsForOldGame ? 0 : 1;
			const FString Problem = bIsForOldGame ? FReleasedGame::FindProblem(FindTriggers(File)) : FString();
			if (not Problem.IsEmpty())
			{
				AddError(FString::Printf(TEXT("\"%s\" is saved with version %d, but the released game does not know it: %s"),
				                         *WorldBuilderStatements::Get(Kind).Name.ToString(), GetVersion(File), *Problem));
				break;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("Some lines are for both games and some only for the new one: %d and %d"), ForOldGame, ForNewGame),
	         ForOldGame > 0 && ForNewGame > 0);
	return true;
}

/**
 * Saved maps hold numbers instead of names. When somebody puts a new one in the middle of a list, every map of the players changes:
 * "Win the match" becomes "Lose the match". The lines of the triggers and their fields, in the order of the released game.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11KindsTest, "RTS.WorldBuilder.Attack11.LinesKeepTheirNumbers",
	WorldBuilderAttack11OldGamePrivate::Flags)

bool FWorldBuilderAttack11KindsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11OldGamePrivate;
	CheckNumbers(*this, TEXT("Lines of a trigger"), {
		EKind::MatchStarts, EKind::TimePassed, EKind::EveryMinutes, EKind::UnitsEnter, EKind::UnitsLeave, EKind::TargetDestroyed,
		EKind::ForceArrived, EKind::BaseAttacked, EKind::ObjectiveCompleted, EKind::ObjectiveFailed, EKind::TriggerRan, EKind::ResourceReached,
		EKind::ObjectiveIsDone, EKind::ObjectiveIsOpen, EKind::TargetIsAlive, EKind::TargetIsDestroyed, EKind::UnitsInRegion, EKind::TimeIsAfter,
		EKind::TimeIsBefore, EKind::DifficultyIsAtLeast, EKind::TriggerHasRun, EKind::HasResource, EKind::Chance, EKind::ShowMessage,
		EKind::PlayLine, EKind::SendForce, EKind::CreateUnits, EKind::OrderAttack, EKind::DestroyTarget, EKind::EndQuietTime,
		EKind::StartObjective, EKind::CompleteObjective, EKind::FailObjective, EKind::RevealRegion, EKind::GiveResource, EKind::TakeResource,
		EKind::PingPlace, EKind::MarkPlace, EKind::UnmarkPlace, EKind::MoveCamera, EKind::Wait, EKind::RunTrigger, EKind::TurnTriggerOn,
		EKind::TurnTriggerOff, EKind::WinMatch, EKind::LoseMatch, EKind::SetObjectiveTitle, EKind::SetObjectiveDescription,
		EKind::CompleteThisObjective, EKind::FailThisObjective, EKind::SetThisTitle, EKind::SetThisDescription, EKind::VariableReaches,
		EKind::VariableIs, EKind::SetVariable, EKind::ChangeVariable, EKind::IfBlock, EKind::ThenBlock, EKind::ElseBlock, EKind::EndBlock,
		EKind::CallStrike, EKind::SideLostAll, EKind::SideHasUnits, EKind::SideHasKind, EKind::TargetWeakened, EKind::TargetIsWeakened,
		EKind::TargetFights, EKind::TargetIsFighting, EKind::OrderRetreat, EKind::OrderDigIn, EKind::AddObjectiveTime, EKind::SetEnemyIncome,
		EKind::SetEnemyArmyLimit, EKind::ShowReinforcements, EKind::ShowRoute, EKind::FlyInUnits, EKind::AllowUnits, EKind::BlockUnits,
		EKind::ShowCountdown, EKind::HideCountdown, EKind::DeliverBuilding, EKind::PlayMusic, EKind::StopMusic, EKind::MarkTarget,
		EKind::UnmarkTarget, EKind::CraneTaken, EKind::CraneIsHeld, EKind::SquadEntersBuilding, EKind::SquadIsInBuilding, EKind::PlayAmbience,
		EKind::StopAmbience, EKind::BattleMusic, EKind::ChangeLight, EKind::TurnLightsOn, EKind::TurnLightsOff, EKind::ShowFog, EKind::RemoveFog,
		EKind::ShowExplosion, EKind::ShakeCamera, EKind::ShowFire, EKind::HoldCamera, EKind::PromoteTarget, EKind::RepairTarget,
		EKind::StopTarget, EKind::ResourcesUsedUp, EKind::ResourcesRunLow, EKind::ResourcesAreUsedUp, EKind::ResourcesAreLow,
		EKind::EnergyRunsShort, EKind::EnergyIsShort, EKind::VehicleDugOut, EKind::FlyCamera, EKind::ShowTitle, EKind::SetEndText,
		EKind::DropCrate, EKind::GrantStrike, EKind::CaptureTaken, EKind::CaptureIsHeld
	});
	CheckNumbers(*this, TEXT("Fields of a line"), {
		EField::Minutes, EField::Seconds, EField::Number, EField::Percent, EField::Amount, EField::Region, EField::Place, EField::Target,
		EField::Force, EField::Attackers, EField::Objective, EField::Trigger, EField::Side, EField::Resource, EField::Compare, EField::Difficulty,
		EField::Speaker, EField::Line, EField::Text, EField::Unit, EField::Bases, EField::Variable, EField::Value, EField::Needs, EField::Strike,
		EField::UnitKind, EField::Building, EField::Music, EField::Icon, EField::Ambience, EField::Switch, EField::ExplosionSize,
		EField::FireSize, EField::SunYaw, EField::SunHeight, EField::SunBrightness, EField::MapFog, EField::DateText
	});
	return true;
}

/** The same for what can be chosen in a field, also in the lists that belong to the game: a message would come from another face. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack11ChoicesTest, "RTS.WorldBuilder.Attack11.ChoicesKeepTheirNumbers",
	WorldBuilderAttack11OldGamePrivate::Flags)

bool FWorldBuilderAttack11ChoicesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack11OldGamePrivate;
	CheckNumbers<ERTSPortraitTypes>(*this, TEXT("Speakers"), {
		ERTSPortraitTypes::None, ERTSPortraitTypes::GermanAnnouncer, ERTSPortraitTypes::SovietHazmat, ERTSPortraitTypes::SovietCortexCommander,
		ERTSPortraitTypes::SovietCyborgEmissive, ERTSPortraitTypes::GermanScavengers, ERTSPortraitTypes::GermanResistanceInfantry,
		ERTSPortraitTypes::GermanSniper, ERTSPortraitTypes::GermanVultures, ERTSPortraitTypes::GermanMechanizedPioneers,
		ERTSPortraitTypes::GermanCommando, ERTSPortraitTypes::SovietMosin, ERTSPortraitTypes::GermanTigerLoader,
		ERTSPortraitTypes::GermanLuchsScavenger, ERTSPortraitTypes::SovietIS2Driver, ERTSPortraitTypes::SovietInterceptStarik,
		ERTSPortraitTypes::SovietSturmovikPilot
	});
	CheckNumbers<EWorldBuilderStrike>(*this, TEXT("Strikes"), {
		EWorldBuilderStrike::ReconFlight, EWorldBuilderStrike::Strafing, EWorldBuilderStrike::GroundAttack, EWorldBuilderStrike::CarpetBombing,
		EWorldBuilderStrike::Barrage, EWorldBuilderStrike::LargeBarrage, EWorldBuilderStrike::RadixiteRocket, EWorldBuilderStrike::FreezeStrike,
		EWorldBuilderStrike::Minefield, EWorldBuilderStrike::FlareCurtain, EWorldBuilderStrike::FireBarrage, EWorldBuilderStrike::Paratroopers
	});
	CheckNumbers<EWorldBuilderTriggerLine>(*this, TEXT("Lines of the announcer"), {
		EWorldBuilderTriggerLine::Reinforcements, EWorldBuilderTriggerLine::HarvesterUnderFire, EWorldBuilderTriggerLine::LowEnergy,
		EWorldBuilderTriggerLine::EnergyRestored, EWorldBuilderTriggerLine::ResearchComplete, EWorldBuilderTriggerLine::NewBuilding,
		EWorldBuilderTriggerLine::HarvesterLost, EWorldBuilderTriggerLine::HeavyVehicleLost, EWorldBuilderTriggerLine::RadixiteFull
	});
	CheckNumbers<EWorldBuilderBuilding>(*this, TEXT("Buildings that a plane brings"), {
		EWorldBuilderBuilding::Refinery, EWorldBuilderBuilding::MetalVault, EWorldBuilderBuilding::GammaFacility, EWorldBuilderBuilding::Barracks,
		EWorldBuilderBuilding::LightFactory, EWorldBuilderBuilding::MechanizedDepot, EWorldBuilderBuilding::Armory,
		EWorldBuilderBuilding::TrainingCentre, EWorldBuilderBuilding::TankFactory, EWorldBuilderBuilding::CommunicationCenter,
		EWorldBuilderBuilding::Airbase, EWorldBuilderBuilding::ExperimentalFactory
	});
	CheckNumbers<EWorldBuilderTriggerSide>(*this, TEXT("Sides"), {
		EWorldBuilderTriggerSide::Players, EWorldBuilderTriggerSide::FirstPlayer, EWorldBuilderTriggerSide::SecondPlayer,
		EWorldBuilderTriggerSide::Enemy
	});
	CheckNumbers<EWorldBuilderCompare>(*this, TEXT("Comparisons"), {
		EWorldBuilderCompare::AtLeast, EWorldBuilderCompare::AtMost, EWorldBuilderCompare::Exactly
	});
	CheckNumbers<EWorldBuilderMarkIcon>(*this, TEXT("Icons on the map"), {
		EWorldBuilderMarkIcon::Warning, EWorldBuilderMarkIcon::Objective, EWorldBuilderMarkIcon::Target, EWorldBuilderMarkIcon::StrongEnemy,
		EWorldBuilderMarkIcon::Convoy, EWorldBuilderMarkIcon::Tanks, EWorldBuilderMarkIcon::Supplies, EWorldBuilderMarkIcon::Train
	});
	CheckNumbers<EWorldBuilderUnitKind>(*this, TEXT("Kinds of units"), {
		EWorldBuilderUnitKind::Infantry, EWorldBuilderUnitKind::TeamWeapons, EWorldBuilderUnitKind::ArmoredCars,
		EWorldBuilderUnitKind::LightTanks, EWorldBuilderUnitKind::MediumTanks, EWorldBuilderUnitKind::HeavyTanks, EWorldBuilderUnitKind::Aircraft
	});
	CheckNumbers<ERTSGameDifficulty>(*this, TEXT("Levels of difficulty"), {
		ERTSGameDifficulty::NewToRTS, ERTSGameDifficulty::Normal, ERTSGameDifficulty::Hard, ERTSGameDifficulty::Brutal,
		ERTSGameDifficulty::Ironman
	});
	CheckNumbers<ESkirmishPersonality>(*this, TEXT("Personalities of the enemy"), {
		ESkirmishPersonality::Balanced, ESkirmishPersonality::Aggressive, ESkirmishPersonality::Defensive, ESkirmishPersonality::Steamroller
	});
	CheckNumbers<ESkirmishBuildFocus>(*this, TEXT("What the enemy builds"), {
		ESkirmishBuildFocus::Normal, ESkirmishBuildFocus::InfantryAndArmoredCars, ESkirmishBuildFocus::TankLover,
		ESkirmishBuildFocus::HeavyTankRoller, ESkirmishBuildFocus::Turtle
	});
	return true;
}

#endif
