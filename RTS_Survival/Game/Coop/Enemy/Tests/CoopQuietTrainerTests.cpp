#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if WITH_DEV_AUTOMATION_TESTS && RTS_WITH_MAP_TESTS

#include "../Policy/CoopEnemyPolicy.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Enemy/TrainingAndUnitCreation/EnemyBuildingTrainer/EnemyBuildingTrainerComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopQuietTrainerTest, "RTS.Coop.Enemy.QuietTrainerExit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopQuietTrainerTest::RunTest(const FString&)
{
	UWorld* const World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Transient trainer world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	AActor* const Barracks = World->SpawnActor<AActor>();
	if (not TestNotNull(TEXT("Barracks fixture"), Barracks))
	{
		return false;
	}
	auto* const Trainer = NewObject<UEnemyBuildingTrainerComponent>(Barracks);
	auto* const Exit = NewObject<USceneComponent>(Barracks, Trainer->ExitPointComponentName);
	Barracks->SetRootComponent(Exit);
	Exit->RegisterComponent();
	Trainer->RegisterComponent();

	// Berlin layout and the two exits used by the same quiet training batch.
	const FVector ConcreteExit(-20150, -21430, -10);
	const FVector HomeExit(9009.42, -17914.76, -10);
	constexpr uint8 ProbeSubtype = 0;
	const FTrainingOption Squad(EAllUnitType::UNType_Squad, ProbeSubtype);
	Exit->SetWorldLocation(ConcreteExit);
	TestTrue(TEXT("Ordinary trainer accepts the squad"), Trainer->GetCanTrainOption(Squad));

	FCoopEnemyPolicy Policy;
	Policy.M_MatchWorld = World;
	Policy.M_Map.Bounds = FBox(FVector(500, -35200, -2000), FVector(15000, -12000, 2000));
	TGuardValue<FCoopEnemyPolicy*> RestorePolicy(FCoopEnemyPolicy::Active, &Policy);
	TestFalse(TEXT("Quiet selection excludes the remote concrete barracks"), Trainer->GetCanTrainOption(Squad));
	Exit->SetWorldLocation(HomeExit);
	TestTrue(TEXT("Quiet selection retains the home barracks"), Trainer->GetCanTrainOption(Squad));
	Exit->SetWorldLocation(ConcreteExit);
	Policy.M_Map.Alarm.Phase = ECoopEnemyPhase::ActiveWar;
	TestTrue(TEXT("War restores remote production"), Trainer->GetCanTrainOption(Squad));
	return not HasAnyErrors();
}

#endif
