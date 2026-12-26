// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Audio/Ambience/RTSAmbienceSubsystem.h"
#include "RTS_Survival/Game/Coop/Players/Sound/CoopSoundscape.h"
#include "RTS_Survival/Music/DynamicMusic/RTSDynamicMusicSubsystem.h"

namespace CoopSoundscapeTests
{
	class FTestWorld
	{
	public:
		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->SetBegunPlay(true);
		}

		~FTestWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		UWorld* World = nullptr;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopSoundscapeTest, "RTS.Coop.Players.Soundscape",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopSoundscapeTest::RunTest(const FString& Parameters)
{
	const CoopSoundscapeTests::FTestWorld Scene;
	UWorld& World = *Scene.World;
	const URTSDynamicMusicSubsystem* const Music = URTSDynamicMusicSubsystem::Get(&World);
	const URTSAmbienceSubsystem* const Ambience = URTSAmbienceSubsystem::Get(&World);
	if (not TestNotNull(TEXT("music"), Music) || not TestNotNull(TEXT("ambience"), Ambience))
	{
		return false;
	}
	// A run without a sound device starts no ambience; the battle music runs without one too.
	const bool bHasSound = World.GetAudioDeviceRaw() != nullptr;
	const ERTSAmbienceType Playing = bHasSound ? ERTSAmbienceType::RuinedCity : ERTSAmbienceType::None;

	FCoopSoundscape Soundscape;
	TestFalse(TEXT("silent before the match"), Soundscape.GetIsActive() || Music->GetIsEnabled());
	Soundscape.Start(World);
	Soundscape.Start(World);
	TestTrue(TEXT("battle music on"), Soundscape.GetIsActive() && Music->GetIsEnabled());
	TestTrue(TEXT("ruined city around"), Ambience->GetCurrentAmbienceType() == Playing);

	FCoopSoundscape Other;
	Other.Stop(World);
	TestTrue(TEXT("only the one that started it stops it"), Music->GetIsEnabled());

	Soundscape.Stop(World);
	TestFalse(TEXT("battle music off"), Soundscape.GetIsActive() || Music->GetIsEnabled());
	TestTrue(TEXT("no ambience left"), Ambience->GetCurrentAmbienceType() == ERTSAmbienceType::None);

	Soundscape.Start(World);
	TestTrue(TEXT("starts again after a reconnect"), Music->GetIsEnabled());
	Soundscape.Stop(World);
	return true;
}

#endif
