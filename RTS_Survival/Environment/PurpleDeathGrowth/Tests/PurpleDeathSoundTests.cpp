// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathOrganism.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathSpeaker.h"
#include "UObject/UObjectIterator.h"

namespace PurpleDeathSoundTests
{
	constexpr float TickSeconds = 0.1f;
	const FName NestA(TEXT("Nest_A"));
	const FName NestB(TEXT("Nest_B"));
	const FName NestC(TEXT("Nest_C"));
	const FName ArteryA(TEXT("Artery_A"));
	const FName ArteryB(TEXT("Artery_B"));
	const FName Heart(TEXT("Heart"));

	/** Flat ground and one player who hears from a fixed place. */
	class FSoundWorld
	{
	public:
		explicit FSoundWorld(const FVector& Ear)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			Growth = World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
			AActor* const Floor = World->SpawnActor<AActor>();
			UBoxComponent* const Slab = NewObject<UBoxComponent>(Floor);
			Floor->SetRootComponent(Slab);
			Slab->SetBoxExtent(FVector(60000.f, 60000.f, 100.f));
			Slab->SetWorldLocation(FVector(0.f, 0.f, -100.f));
			Slab->SetCollisionObjectType(ECC_WorldStatic);
			Slab->SetCollisionResponseToAllChannels(ECR_Block);
			Slab->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Slab->RegisterComponent();
			World->InitializeActorsForPlay(FURL());
			World->SetBegunPlay(true);
			Player = World->SpawnActor<APlayerController>();
			MoveEar(Ear);
		}

		~FSoundWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		void MoveEar(const FVector& Ear) const
		{
			Player->SetAudioListenerAttenuationOverride(nullptr, Ear);
		}

		void Tick() const
		{
			Growth->Tick(TickSeconds);
		}

		int32 CountComponents() const
		{
			int32 Count = 0;
			for (TObjectIterator<UAudioComponent> It; It; ++It)
			{
				Count += It->GetWorld() == World ? 1 : 0;
			}
			return Count;
		}

		UWorld* World = nullptr;
		UPurpleDeathGrowthSubsystem* Growth = nullptr;
		APlayerController* Player = nullptr;
	};

	int32 GetCuesPlayed(const FSoundWorld& Map)
	{
		const APurpleDeathSpeaker* const Speaker = Map.Growth->GetSpeaker();
		return Speaker != nullptr ? Speaker->GetNumCuesPlayed() : -1;
	}
}

constexpr EAutomationTestFlags PurpleDeathSoundTestFlags =
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathVoiceTest, "RTS.PurpleDeath.Sound.VoiceLimit", PurpleDeathSoundTestFlags)

bool FPurpleDeathVoiceTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSoundTests;
	// Everything the growth has, packed round one ear: far more than there are voices for.
	FSoundWorld Map(FVector(0.f, 0.f, 600.f));
	UPurpleDeathGrowthSubsystem& Growth = *Map.Growth;
	const FVector A(1800.f, 0.f, 0.f);
	const FVector B(-1800.f, 0.f, 0.f);
	const FVector C(0.f, 1800.f, 0.f);
	const FVector H(0.f, -2200.f, 0.f);
	int32 MostBeats = 0;
	int32 MostCrawls = 0;
	int32 MostCues = 0;
	int32 MostVoices = 0;
	int32 MostComponents = 0;
	const auto Run = [&](const float Seconds)
	{
		for (float Done = 0.f; Done < Seconds; Done += TickSeconds)
		{
			Map.Tick();
			MostComponents = FMath::Max(MostComponents, Map.CountComponents());
			const APurpleDeathSpeaker* const Speaker = Growth.GetSpeaker();
			if (Speaker == nullptr)
			{
				continue;
			}
			MostBeats = FMath::Max(MostBeats, Speaker->GetNumBeats());
			MostCrawls = FMath::Max(MostCrawls, Speaker->GetNumCrawls());
			MostCues = FMath::Max(MostCues, Speaker->GetNumCues());
			MostVoices = FMath::Max(MostVoices, Speaker->GetNumBeats() + Speaker->GetNumCrawls() + Speaker->GetNumCues());
		}
	};
	TestFalse(TEXT("the settings name a sound set"), UPurpleDeathGrowthSettings::Get().Sounds.IsNull());
	Growth.WarnNest(NestA, A, 5.f);
	FlushAsyncLoading();
	Run(1.f);
	if (not TestTrue(TEXT("the sounds load"), Growth.GetSpeaker() != nullptr))
	{
		return true;
	}
	TestEqual(TEXT("a warning is heard"), Growth.GetSpeaker()->GetNumBeats(), 1);
	Run(4.f);
	(void)Growth.OpenNest(NestA, A, 4000.f, 50.f);
	(void)Growth.OpenNest(NestB, B, 4000.f, 50.f);
	(void)Growth.OpenNest(NestC, C, 4000.f, 50.f);
	(void)Growth.OpenArtery(ArteryA, {A, H}, (A + H) / 2.f);
	(void)Growth.OpenArtery(ArteryB, {B, H}, (B + H) / 2.f);
	(void)Growth.OpenHeart(Heart, H, 3000.f, 500.f, 5000.f, 5.f);
	Run(40.f);
	TestTrue(TEXT("bursts were heard"), GetCuesPlayed(Map) >= 2);

	// One tick here is one update of the sounds; in the game there are ten a second.
	const auto TimeTicks = [&Map](const FVector& Ear)
	{
		constexpr int32 NumTicks = 200;
		Map.MoveEar(Ear);
		Map.Tick();
		const double Start = FPlatformTime::Seconds();
		for (int32 Tick = 0; Tick < NumTicks; ++Tick)
		{
			Map.Tick();
		}
		return (FPlatformTime::Seconds() - Start) * 1000.0 / NumTicks;
	};
	const double FarMs = TimeTicks(FVector(50000.f, 0.f, 600.f));
	const double NearMs = TimeTicks(FVector(0.f, 0.f, 600.f));
	AddInfo(FString::Printf(TEXT("cost: the voices take %.4f ms per update (%.4f near, %.4f out of earshot)"),
	                        NearMs - FarMs, NearMs, FarMs));

	const int32 BeforeArtery = GetCuesPlayed(Map);
	Growth.KillGrowth(ArteryB);
	Run(TickSeconds);
	TestEqual(TEXT("a weak spot that is shot bursts"), GetCuesPlayed(Map), BeforeArtery + 1);
	Run(10.f);
	const int32 BeforeNest = GetCuesPlayed(Map);
	Growth.KillGrowth(NestA);
	Run(TickSeconds);
	TestEqual(TEXT("an artery that dies with its nest does not"), GetCuesPlayed(Map), BeforeNest + 1);
	Growth.KillGrowth(Heart);
	Run(5.f);
	TestEqual(TEXT("the dead have no beat"), Growth.GetSpeaker()->GetNumBeats(), 0);
	AddInfo(FString::Printf(TEXT("most voices %d of %d (beats %d, crawl %d, single %d), audio components %d"), MostVoices,
	                        APurpleDeathSpeaker::MaxVoices, MostBeats, MostCrawls, MostCues, MostComponents));
	TestEqual(TEXT("no more than six voices"), APurpleDeathSpeaker::MaxVoices, 6);
	TestTrue(TEXT("the limit holds"), MostVoices <= APurpleDeathSpeaker::MaxVoices);
	TestEqual(TEXT("and no other audio component exists"), MostComponents, APurpleDeathSpeaker::MaxVoices);
	TestEqual(TEXT("all beat voices were wanted"), MostBeats, APurpleDeathSpeaker::NumBeatVoices);
	TestEqual(TEXT("both crawl voices too"), MostCrawls, APurpleDeathSpeaker::NumCrawlVoices);
	TestEqual(TEXT("and both single voices"), MostCues, APurpleDeathSpeaker::NumCueVoices);
	Run(70.f);
	TestTrue(TEXT("nothing is left when it sleeps"), Growth.GetSpeaker() == nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathOldSoundTest, "RTS.PurpleDeath.Sound.GuestHearsNoHistory", PurpleDeathSoundTestFlags)

bool FPurpleDeathOldSoundTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSoundTests;
	const FVector Near(0.f, 0.f, 600.f);
	const FVector Nest(1500.f, 0.f, 0.f);
	FSoundWorld Host(FVector(50000.f, 0.f, 600.f));
	FSoundWorld Guest(Near);
	FSoundWorld Late(Near);
	FSoundWorld Behind(Near);
	TArray<TArray<uint8>> Kept;
	Host.Growth->OnHostEvent.AddLambda([&](const TConstArrayView<uint8> Row)
	{
		(void)Guest.Growth->ApplyHostEvent(Row);
		Kept.Emplace(Row);
	});
	const auto Run = [&](const float Seconds)
	{
		for (float Done = 0.f; Done < Seconds; Done += TickSeconds)
		{
			Host.Tick();
			Guest.Tick();
		}
	};
	Host.Growth->WarnNest(NestA, Nest, 3.f);
	FlushAsyncLoading();
	Run(3.f);
	(void)Host.Growth->OpenNest(NestA, Nest, 3000.f, 50.f);
	Run(2.f);
	TestEqual(TEXT("the guest hears the burst from the row alone"), GetCuesPlayed(Guest), 1);
	TestEqual(TEXT("the host is far away and hears nothing"), GetCuesPlayed(Host), 0);

	Host.Growth->KillGrowth(NestA);
	TArray<uint8> State;
	Host.Growth->CaptureState(State);
	TestTrue(TEXT("state"), Late.Growth->ApplyState(State));
	FlushAsyncLoading();
	Late.Tick();
	TestEqual(TEXT("a state is silent"), GetCuesPlayed(Late), 0);

	// A connection that stood still delivers everything at once.
	Run(12.f);
	for (const TArray<uint8>& Row : Kept)
	{
		TestTrue(TEXT("row"), Behind.Growth->ApplyHostEvent(Row));
	}
	FlushAsyncLoading();
	Behind.Tick();
	Behind.Tick();
	TestEqual(TEXT("rows of long ago are silent"), GetCuesPlayed(Behind), 0);
	TestEqual(TEXT("the guest that was there heard burst and death"), GetCuesPlayed(Guest), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathBeatTest, "RTS.PurpleDeath.Sound.BeatInStep", PurpleDeathSoundTestFlags)

bool FPurpleDeathBeatTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSoundTests;
	const UPurpleDeathSoundSet* const Sounds = UPurpleDeathGrowthSettings::Get().Sounds.LoadSynchronous();
	if (not TestTrue(TEXT("sound set"), Sounds != nullptr))
	{
		return true;
	}
	FSoundWorld Map(FVector(0.f, 0.f, 600.f));
	(void)Map.Growth->OpenNest(NestA, FVector(1800.f, 0.f, 0.f), 4000.f, 50.f);
	(void)Map.Growth->OpenHeart(Heart, FVector(-2200.f, 0.f, 0.f), 3000.f, 0.f, 0.f, 0.f);
	const auto TestLoop = [&](const TCHAR* Name, const FName Id, const FPurpleDeathBeatLoop& Loop)
	{
		const FPurpleDeathBody* const Body = Map.Growth->FindBody(Id);
		const float Rate = Body != nullptr && Body->Organism.IsValid() ? Body->Organism->GetBeatsPerSecond() : 0.f;
		const float InFile = IsValid(Loop.Sound) ? Loop.Beats / Loop.Sound->Duration : 0.f;
		AddInfo(FString::Printf(TEXT("%s: the body swells %.4f times a second, the file beats %.4f"), Name, Rate, InFile));
		TestTrue(Name, Rate > 0.f && FMath::IsNearlyEqual(Rate, InFile, 0.001f));
	};
	TestLoop(TEXT("nest"), NestA, Sounds->NestBeat);
	TestLoop(TEXT("heart"), Heart, Sounds->HeartBeat);

	// The loop of the heart starts half a second late and has to come back without a jump.
	constexpr float LoopSeconds = 25.f;
	constexpr int32 Beats = 7;
	constexpr float HalfSecond = 0.5f;
	double Heard = -HalfSecond;
	double Clock = 0.0;
	float Furthest = 0.f;
	for (; Clock < 60.0; Clock += TickSeconds)
	{
		const float Pitch = APurpleDeathSpeaker::GetCatchUpPitch(FMath::Frac(Heard / LoopSeconds + 1.0),
		                                                         FMath::Frac(Clock / LoopSeconds), Beats, LoopSeconds);
		Furthest = FMath::Max(Furthest, FMath::Abs(Pitch - 1.f));
		Heard += TickSeconds * Pitch;
	}
	AddInfo(FString::Printf(TEXT("after a minute %.3f s off, pitch changed by %.3f at most"), Clock - Heard, Furthest));
	TestTrue(TEXT("back in step"), FMath::Abs(Clock - Heard) < 0.1);
	TestTrue(TEXT("without a jump"), Furthest <= 0.031f);
	return true;
}

#endif
