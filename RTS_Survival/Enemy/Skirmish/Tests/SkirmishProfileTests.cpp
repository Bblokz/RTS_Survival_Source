#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishConstructionComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishScoutingComponent.h"
#include "RTS_Survival/Enemy/Skirmish/StrikeDivisionSkirmishComponent.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishEnemyController.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishProfilesTest, "RTS.Skirmish.Profiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishProfilesTest::RunTest(const FString& Parameters)
{
	const FEnemyLevelTraining Roster;
	const auto Profile = [&Roster](const ESkirmishPersonality Personality, const ESkirmishBuildFocus Focus, const bool bStrike = false)
	{
		FEnemyAIMissionSettings Settings;
		Settings.bAllowBuilding = true;
		ASkirmishEnemyController::ApplySkirmishProfile(Settings, Roster, Personality, Focus, bStrike);
		return Settings;
	};
	const auto Normal = Profile(ESkirmishPersonality::Balanced, ESkirmishBuildFocus::Normal);
	const auto Heavy = Profile(ESkirmishPersonality::Steamroller, ESkirmishBuildFocus::HeavyTankRoller);
	const auto Infantry = Profile(ESkirmishPersonality::Aggressive, ESkirmishBuildFocus::InfantryAndArmoredCars);
	const auto Turtle = Profile(ESkirmishPersonality::Defensive, ESkirmishBuildFocus::Turtle);
	const auto Strike = Profile(ESkirmishPersonality::Balanced, ESkirmishBuildFocus::InfantryAndArmoredCars, true);
	TestFalse(TEXT("Normal uses full roster"), Normal.GetHasTrainingRestriction());
	TestTrue(TEXT("Heavy economy sustains extra harvesters"), Heavy.MaxHarvestersPerRefinery > Normal.MaxHarvestersPerRefinery);
	TestTrue(TEXT("Steamroller waits for a larger group"), Heavy.MinPickedUnitsForAction > Normal.MinPickedUnitsForAction);
	TestTrue(TEXT("Aggressive can field a smaller group"), Infantry.MinPickedUnitsForAction < Normal.MinPickedUnitsForAction);
	TestTrue(TEXT("Infantry doctrine includes Mosin squads"), Infantry.RestrictTrainingToSquads.Contains(ESquadSubtype::Squad_Rus_Mosin));
	TestTrue(TEXT("Infantry doctrine includes BA-12 cars"), Infantry.RestrictTrainingToTanks.Contains(ETankSubtype::Tank_Ba12));
	TestFalse(TEXT("Infantry doctrine excludes KV-1 tanks"), Infantry.RestrictTrainingToTanks.Contains(ETankSubtype::Tank_KV_1));
	TestTrue(TEXT("Defensive doctrine reaches the mission brain"), Turtle.StrategicAIBehaviour == EEnemyStrategicAIBehaviour::PreferDefensive);
	TestFalse(TEXT("Strike leaves unit production to nomadic vehicles"), Strike.bAllowUnitTraining);
	TestFalse(TEXT("Strike skips Soviet construction"), Strike.bAllowBuilding);
	TestFalse(TEXT("Strike receives no Soviet roster restriction"), Strike.GetHasTrainingRestriction());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkirmishMissionIsolationTest, "RTS.Skirmish.MissionIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSkirmishMissionIsolationTest::RunTest(const FString& Parameters)
{
	AEnemyController* Mission = GetMutableDefault<AEnemyController>();
	ASkirmishEnemyController* Skirmish = GetMutableDefault<ASkirmishEnemyController>();
	TestNull(TEXT("Mission controller has no skirmish construction"), Mission->GetDefaultSubobjectByName(TEXT("SkirmishConstruction")));
	TestNull(TEXT("Mission controller has no skirmish scouting"), Mission->GetDefaultSubobjectByName(TEXT("SkirmishScouting")));
	TestNull(TEXT("Mission controller has no nomadic planner"), Mission->GetDefaultSubobjectByName(TEXT("StrikeDivisionSkirmish")));
	TestNotNull(TEXT("Skirmish controller has Soviet construction"), Skirmish->GetDefaultSubobjectByName(TEXT("SkirmishConstruction")));
	TestNotNull(TEXT("Skirmish controller has scouting"), Skirmish->GetDefaultSubobjectByName(TEXT("SkirmishScouting")));
	TestNotNull(TEXT("Skirmish controller has Strike Division support"), Skirmish->GetDefaultSubobjectByName(TEXT("StrikeDivisionSkirmish")));
	return true;
}
#endif



