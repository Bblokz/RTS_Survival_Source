// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathDevourHouses.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathOrganism.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathSpeaker.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathSpine.h"
#include "Sound/SoundWave.h"
#include "UObject/UObjectIterator.h"

/**
 * -RTSPurpleDeathEar: an automatic match hears the growth. The view stays at a nest and, every other quarter of a
 * minute, at the ruin nearest to it that is being eaten; the same places on both PCs.
 */
namespace PurpleDeathTestEar
{
	FVector FindPlace(const UPurpleDeathGrowthSubsystem& Growth, const FVector& Nest)
	{
		constexpr float PlaceSeconds = 15.f;
		const bool bAtRuin = FMath::FloorToInt32(Growth.GetGrowthTime() / PlaceSeconds) % 2 == 1;
		TArray<FPurpleDeathGrip> Grips;
		if (bAtRuin)
		{
			Growth.GetDevour().AppendGrips(Grips, Growth.GetGrowthTime());
		}
		FVector Best = Nest;
		double BestDistance = TNumericLimits<double>::Max();
		for (const FPurpleDeathGrip& Grip : Grips)
		{
			const double Distance = FVector::Dist2D(Grip.Location, Nest);
			if (Grip.Kind == EPurpleDeathGripKind::EatenRuin && Distance < BestDistance)
			{
				Best = Grip.Location;
				BestDistance = Distance;
			}
		}
		return Best;
	}

	const FPurpleDeathBody* FindNest(const UPurpleDeathGrowthSubsystem& Growth)
	{
		for (const TCHAR* const Id : {TEXT("Nest_Arc"), TEXT("Nest_Invalides"), TEXT("Nest_Tower")})
		{
			const FPurpleDeathBody* const Body = Growth.FindBody(Id);
			if (Body != nullptr && Body->GetIsAlive())
			{
				return Body;
			}
		}
		return nullptr;
	}

	void Hold(UWorld& World)
	{
		const UPurpleDeathGrowthSubsystem* const Growth = World.GetSubsystem<UPurpleDeathGrowthSubsystem>();
		const FPurpleDeathBody* const Nest = IsValid(Growth) ? FindNest(*Growth) : nullptr;
		APlayerController* const Player = World.GetFirstPlayerController();
		if (Nest == nullptr || not IsValid(Player))
		{
			return;
		}
		static TWeakObjectPtr<ACameraActor> Camera;
		if (not Camera.IsValid() || Camera->GetWorld() != &World)
		{
			Camera = World.SpawnActor<ACameraActor>();
		}
		if (Camera.IsValid())
		{
			constexpr double UpCm = 1200.0;
			Camera->SetActorLocation(FindPlace(*Growth, Nest->Location) + FVector(0.0, 0.0, UpCm));
			Player->SetViewTarget(Camera.Get());
		}
	}

	bool Tick(float)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* const World = Context.WorldType == EWorldType::Game ? Context.World() : nullptr;
			if (IsValid(World) && World->HasBegunPlay())
			{
				Hold(*World);
			}
		}
		return true;
	}

	const FDelayedAutoRegisterHelper Start(EDelayedRegisterRunPhase::EndOfEngineInit, []
	{
		constexpr float StepSeconds = 0.5f;
		if (FParse::Param(FCommandLine::Get(), TEXT("RTSPurpleDeathEar")))
		{
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick), StepSeconds);
		}
	});
}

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

namespace PurpleDeathSoundTests
{
	constexpr float WideCover = 20000.f;

	/** A nest, an ear beside it and the danger sounds; the speaker is driven by hand, as the subsystem does it. */
	class FDangerWorld
	{
	public:
		FDangerWorld()
			: Map(FVector(0.f, 0.f, 600.f))
		{
			(void)Map.Growth->OpenNest(NestA, FVector(1200.f, 0.f, 0.f), 4000.f, 50.f);
			FlushAsyncLoading();
			Map.Tick();
			Speaker = const_cast<APurpleDeathSpeaker*>(Map.Growth->GetSpeaker());
			if (Speaker != nullptr)
			{
				// One voice a call, so no frame makes them all.
				for (int32 Voice = 0; Voice < APurpleDeathSpeaker::MaxDangerVoices; ++Voice)
				{
					const int32 Before = Map.CountComponents();
					Speaker->SetScene({}, 0.f);
					MostVoicesInOneCall = FMath::Max(MostVoicesInOneCall, Map.CountComponents() - Before);
				}
				FlushAsyncLoading();
			}
		}

		void Tick(const TConstArrayView<FPurpleDeathGrip> Grips = {}, const float Area = 0.f)
		{
			Speaker->SetScene(Grips, Area);
			Map.Tick();
		}

		FSoundWorld Map;
		APurpleDeathSpeaker* Speaker = nullptr;
		int32 MostVoicesInOneCall = 0;
	};

	EPurpleDeathCue Spine(const int32 Kind, const EPurpleDeathSpineMoment Moment)
	{
		return PurpleDeathSounds::GetSpineCue(Kind, Moment);
	}
}

namespace PurpleDeathSoundTests
{
	/** @return Which of these walls a strain at this place belongs to. */
	int32 FindWallNumber(const TArray<FVector>& Middles, const FVector& Place)
	{
		FPurpleDeathNearestWall Nearest(Place);
		for (int32 Wall = 0; Wall < Middles.Num(); ++Wall)
		{
			Nearest.Look(Middles[Wall], float(Wall));
		}
		return FMath::RoundToInt(Nearest.SquareMetres);
	}

	constexpr int32 NumStrainingWalls = 60;

	/** @brief Every wall of a turned house far from the middle of the map strains once, on the host and as the guest reads it. */
	int32 CountWrongWalls(int32& OutNumStrained)
	{
		constexpr float Now = 12.f;
		const FTransform House(FRotator(0.f, 37.3f, 0.f), FVector(-41234.56, 38765.43, 212.34));
		FRandomStream Random(7);
		TArray<FVector> Middles;
		FPurpleDeathDevourNews Rest;
		for (int32 Wall = 0; Wall < NumStrainingWalls; ++Wall)
		{
			const FVector Local(Random.FRandRange(-900.f, 900.f), Random.FRandRange(-600.f, 600.f), 350.f * (Wall % 6));
			Middles.Add(House.TransformPosition(Local));
			Rest.Strains.Add({Middles[Wall], 9.f});
		}
		int32 NumWrong = 0;
		while (not Rest.GetIsEmpty())
		{
			FPurpleDeathDevourNews Sent;
			FPurpleDeathDevourNews OnGuest;
			TArray<uint8> Bytes;
			Sent.TakeRowFrom(Rest);
			Sent.Encode(Bytes, Now);
			(void)FPurpleDeathDevourNews::Decode(Bytes, Now, OnGuest);
			for (const FPurpleDeathStrainEntry& Strain : OnGuest.Strains)
			{
				NumWrong += FindWallNumber(Middles, Middles[OutNumStrained]) == OutNumStrained ? 0 : 1;
				NumWrong += FindWallNumber(Middles, Strain.Location) == OutNumStrained ? 0 : 1;
				++OutNumStrained;
			}
		}
		return NumWrong;
	}

	/** @return Volume of the strain that was started at this place; below 0 when there is none. */
	float GetStrainLoudness(const APurpleDeathSpeaker& Speaker, const FVector& Street)
	{
		TArray<UAudioComponent*> Voices;
		Speaker.GetComponents(Voices);
		UAudioComponent* const* const Found = Voices.FindByPredicate([&Street](const UAudioComponent* Voice)
		{
			return IsValid(Voice->Sound) && Voice->Sound->GetName().StartsWith(TEXT("S_PD_RuinStrains")) &&
				FVector::DistSquared2D(Voice->GetComponentLocation(), Street) < 1.0;
		});
		return Found != nullptr ? (*Found)->VolumeMultiplier : -1.f;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathDangerCueTest, "RTS.PurpleDeath.Sound.WarningFirst", PurpleDeathSoundTestFlags)

bool FPurpleDeathDangerCueTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSoundTests;
	using EMoment = EPurpleDeathSpineMoment;
	FDangerWorld Test;
	if (not TestTrue(TEXT("speaker"), Test.Speaker != nullptr))
	{
		return true;
	}
	Test.Tick();
	APurpleDeathSpeaker& Speaker = *Test.Speaker;
	TestEqual(TEXT("the danger adds its voices once"), Test.Map.CountComponents(),
	          APurpleDeathSpeaker::MaxVoices + APurpleDeathSpeaker::MaxDangerVoices);

	TestEqual(TEXT("one voice a frame"), Test.MostVoicesInOneCall, 1);

	const UPurpleDeathDangerSoundSet* const Set =
		UPurpleDeathGrowthSettings::Get().Sounds.LoadSynchronous()->Danger.LoadSynchronous();
	const float Bulge[] = {PurpleDeathSpineTimes::LancetBulge, PurpleDeathSpineTimes::TuskBulge - PurpleDeathSpineTimes::TuskLead,
	                       PurpleDeathSpineTimes::StandBulge,
	                       PurpleDeathSpineTimes::StandBulge};
	for (int32 Kind = 0; Kind < 4; ++Kind)
	{
		const FPurpleDeathTakes* const Warning = Set->FindCue(Spine(Kind, EMoment::Warning));
		TestTrue(TEXT("every spine warns"), Warning != nullptr && IsValid(Warning->Sound));
		if (Warning != nullptr && IsValid(Warning->Sound))
		{
			TestTrue(TEXT("the warning is as long as the bulge"), FMath::IsNearlyEqual(Warning->Sound->Duration, Bulge[Kind], 0.02f));
		}
	}
	const FPurpleDeathTakes* const Lead = Set->FindCue(Spine(1, EMoment::WindUp));
	if (TestTrue(TEXT("a tusk has a lead"), Lead != nullptr && IsValid(Lead->Sound)))
	{
		TestTrue(TEXT("the lead ends where the warning begins"),
		         FMath::IsNearlyEqual(Lead->Sound->Duration, PurpleDeathSpineTimes::TuskLead, 0.02f));
	}
	for (uint8 Cue = uint8(EPurpleDeathCue::FirstDanger); Cue < uint8(EPurpleDeathCue::Count); ++Cue)
	{
		TestTrue(TEXT("every cue has its entry"), Set->FindCue(EPurpleDeathCue(Cue)) != nullptr);
	}

	// More noise than voices, then warnings from all sides.
	for (int32 Index = 0; Index < 8; ++Index)
	{
		(void)Speaker.PlayCue(Spine(Index % 3 + 1, EMoment::Hurt), FVector(300.f * Index, 600.f, 0.f));
		(void)Speaker.PlayCue(Spine(Index % 3 + 1, EMoment::Death), FVector(300.f * Index, -600.f, 0.f));
	}
	TestEqual(TEXT("all voices are taken"), Speaker.GetNumDangerCues(), APurpleDeathSpeaker::NumDangerCueVoices);
	for (int32 Kind = 0; Kind < 4; ++Kind)
	{
		TestTrue(TEXT("a warning always gets a voice"), Speaker.PlayCue(Spine(Kind, EMoment::Warning), FVector(400.f * Kind, 0.f, 0.f)));
	}
	TestTrue(TEXT("a fifth one too"), Speaker.PlayCue(Spine(1, EMoment::Warning), FVector(1000.f, 1000.f, 0.f)));
	TestFalse(TEXT("noise takes none of them"), Speaker.PlayCue(Spine(1, EMoment::Hurt), FVector(100.f, 0.f, 0.f)));
	TestFalse(TEXT("a hit on the nest neither"), Speaker.PlayCue(EPurpleDeathCue::NestWound, FVector(100.f, 0.f, 0.f)));
	TestFalse(TEXT("nor one that its roots take"), Speaker.PlayCue(EPurpleDeathCue::NestShielded, FVector(100.f, 0.f, 0.f)));
	TestFalse(TEXT("a blow neither"), Speaker.PlayCue(Spine(2, EMoment::Strike), FVector(100.f, 0.f, 0.f)));
	TestFalse(TEXT("a warning further off waits"), Speaker.PlayCue(Spine(3, EMoment::Warning), FVector(2500.f, 0.f, 0.f)));
	TestTrue(TEXT("a nearer one does not"), Speaker.PlayCue(Spine(3, EMoment::Warning), FVector(0.f, 100.f, 0.f)));

	for (int32 Tick = 0; Tick < 40; ++Tick)
	{
		Test.Tick();
	}
	TestEqual(TEXT("they end"), Speaker.GetNumDangerCues(), 0);
	TestTrue(TEXT("a hit is heard"), Speaker.PlayCue(Spine(2, EMoment::Hurt), FVector(200.f, 0.f, 0.f)));
	TestFalse(TEXT("a machine gun is one sound"), Speaker.PlayCue(Spine(2, EMoment::Hurt), FVector(250.f, 0.f, 0.f)));
	TestTrue(TEXT("a hit on the nest"), Speaker.PlayCue(EPurpleDeathCue::NestWound, FVector(1200.f, 0.f, 0.f)));
	for (int32 Tick = 0; Tick < 6; ++Tick)
	{
		Test.Tick();
	}
	TestFalse(TEXT("nests groan once a second"), Speaker.PlayCue(EPurpleDeathCue::NestWound, FVector(1200.f, 0.f, 0.f)));
	TestTrue(TEXT("the nest cramps"), Speaker.PlayCue(EPurpleDeathCue::NestClench, FVector(1200.f, 0.f, 0.f)));
	TestFalse(TEXT("instead of the groan"), Speaker.GetIsPlaying(EPurpleDeathCue::NestWound));
	for (int32 Tick = 0; Tick < 12; ++Tick)
	{
		Test.Tick();
	}
	TestFalse(TEXT("and does not groan meanwhile"), Speaker.PlayCue(EPurpleDeathCue::NestWound, FVector(1200.f, 0.f, 0.f)));
	const USoundWave* const AtHalf = Set->NestClench.Sound;
	const USoundWave* const AtQuarter = Set->NestClenchDeep.Sound;
	TestTrue(TEXT("longer at a quarter"), AtHalf && AtQuarter && AtQuarter->Duration > AtHalf->Duration);
	TestTrue(TEXT("a wind-up"), Speaker.PlayCue(Spine(2, EMoment::WindUp), FVector(700.f, 0.f, 0.f)));
	TestTrue(TEXT("shot in its wind-up"), Speaker.PlayCue(Spine(2, EMoment::Death), FVector(700.f, 0.f, 0.f)));
	TestFalse(TEXT("so no blow is announced"), Speaker.GetIsPlaying(Spine(2, EMoment::WindUp)));
	TestFalse(TEXT("a warning that is over is silent"), Speaker.PlayCue(Spine(0, EMoment::Warning), FVector::ZeroVector, 0.9f));
	TestFalse(TEXT("far away is silent"), Speaker.PlayCue(Spine(1, EMoment::Warning), FVector(40000.f, 0.f, 0.f)));
	TestTrue(TEXT("a strain"), Speaker.PlayCue(EPurpleDeathCue::RuinStrains, FVector(500.f, 0.f, 0.f)));
	Speaker.StopCue(EPurpleDeathCue::RuinStrains, FVector(600.f, 0.f, 0.f));
	TestFalse(TEXT("stops when a shell was faster"), Speaker.GetIsPlaying(EPurpleDeathCue::RuinStrains));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathStrainTest, "RTS.PurpleDeath.Sound.StrainFitsTheWall", PurpleDeathSoundTestFlags)

bool FPurpleDeathStrainTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSoundTests;
	using PurpleDeathDevour::GetStrainVolume;
	TestTrue(TEXT("a small wall is quieter than a middle one"), GetStrainVolume(9.9f) < GetStrainVolume(10.f));
	TestTrue(TEXT("a middle wall is quieter than a large one"), GetStrainVolume(25.9f) < GetStrainVolume(26.f));
	TestEqual(TEXT("a large wall is as loud as before"), GetStrainVolume(26.f), 1.f);
	TestEqual(TEXT("without a wall as loud as before"), GetStrainVolume(FPurpleDeathNearestWall(FVector::ZeroVector).SquareMetres), 1.f);

	int32 NumStrained = 0;
	TestEqual(TEXT("host and guest find the same wall"), CountWrongWalls(NumStrained), 0);
	TestEqual(TEXT("all walls strained on the guest"), NumStrained, NumStrainingWalls);

	FDangerWorld Test;
	if (not TestTrue(TEXT("speaker"), Test.Speaker != nullptr))
	{
		return true;
	}
	Test.Tick();
	const UPurpleDeathDangerSoundSet* const Set =
		UPurpleDeathGrowthSettings::Get().Sounds.LoadSynchronous()->Danger.LoadSynchronous();
	const float Full = Set->RuinStrains.Volume;
	const float Quiet = GetStrainVolume(5.f);
	TestTrue(TEXT("a small wall strains"), Test.Speaker->PlayCue(EPurpleDeathCue::RuinStrains, FVector(500.f, 0.f, 0.f), 0.f, Quiet));
	TestEqual(TEXT("and is quiet"), GetStrainLoudness(*Test.Speaker, FVector(500.f, 0.f, 0.f)), Full * Quiet);
	TestTrue(TEXT("a large wall strains"), Test.Speaker->PlayCue(EPurpleDeathCue::RuinStrains, FVector(-1500.f, 900.f, 0.f)));
	TestEqual(TEXT("and is loud"), GetStrainLoudness(*Test.Speaker, FVector(-1500.f, 900.f, 0.f)), Full);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathGripTest, "RTS.PurpleDeath.Sound.CordsRuinsVehicles", PurpleDeathSoundTestFlags)

bool FPurpleDeathGripTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSoundTests;
	FDangerWorld Test;
	if (not TestTrue(TEXT("speaker"), Test.Speaker != nullptr))
	{
		return true;
	}
	TArray<FPurpleDeathGrip> Grips;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		Grips.Add({EPurpleDeathGripKind::EatenRuin, 100 + Index, NAME_None, FVector(200.f * Index, 300.f, 0.f), 0.5f});
		Grips.Add({EPurpleDeathGripKind::RootCord, Index, NestA, FVector(300.f * Index, 0.f, 0.f), 1.f});
	}
	Grips.Add({EPurpleDeathGripKind::CoatedVehicle, 7, NAME_None, FVector(2000.f, 0.f, 0.f), 0.4f});
	Test.Tick(Grips);
	Test.Tick(Grips);
	TestEqual(TEXT("a vehicle and a ruin"), Test.Speaker->GetNumGrips(), APurpleDeathSpeaker::NumGripVoices);
	TestTrue(TEXT("the cord pulls"), Test.Speaker->GetIsCordHeard());

	// Out of earshot the growth itself remains, so the difference is what the voices take.
	double WorstMs = 0.0;
	const auto TimeTicks = [&Test, &Grips, &WorstMs](const FVector& Ear)
	{
		constexpr int32 NumTicks = 200;
		Test.Map.MoveEar(Ear);
		Test.Tick(Grips, WideCover);
		WorstMs = 0.0;
		double SumMs = 0.0;
		for (int32 Tick = 0; Tick < NumTicks; ++Tick)
		{
			const double Start = FPlatformTime::Seconds();
			Test.Tick(Grips, WideCover);
			const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
			WorstMs = FMath::Max(WorstMs, Ms);
			SumMs += Ms;
		}
		return SumMs / NumTicks;
	};
	// The first round is for the nest to grow up.
	(void)TimeTicks(FVector(50000.f, 0.f, 600.f));
	const double FarMs = TimeTicks(FVector(50000.f, 0.f, 600.f));
	const double NearMs = TimeTicks(FVector(0.f, 0.f, 600.f));
	AddInfo(FString::Printf(TEXT("cost: all danger voices take %.4f ms per update (%.4f near, %.4f out of earshot), slowest near %.4f"),
	                        NearMs - FarMs, NearMs, FarMs, WorstMs));
	TestTrue(TEXT("a wide cover breathes"), Test.Speaker->GetIsBreathing());

	Test.Map.Growth->KillGrowth(NestA);
	Test.Tick(Grips);
	TestFalse(TEXT("the cord of a dead nest is still"), Test.Speaker->GetIsCordHeard());
	Test.Tick();
	TestEqual(TEXT("nothing to eat, nothing to hear"), Test.Speaker->GetNumGrips(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathCallTest, "RTS.PurpleDeath.Sound.CallsAndSilence", PurpleDeathSoundTestFlags)

bool FPurpleDeathCallTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathSoundTests;
	TArray<FPurpleDeathBody> Bodies;
	for (const FName Id : {NestA, NestB, Heart})
	{
		FPurpleDeathBody& Body = Bodies.AddDefaulted_GetRef();
		Body.Id = Id;
		Body.Kind = Id == Heart ? EPurpleDeathBodyKind::Heart : EPurpleDeathBodyKind::Nest;
		Body.OpenTime = 0.f;
	}
	TArray<FPurpleDeathBody> Other = {Bodies[2], Bodies[0], Bodies[1]};
	constexpr int32 NumSlots = 60;
	int32 NumCalls = 0;
	int32 NumSilent = 0;
	float LastTime = 0.f;
	float LeastGap = MAX_flt;
	for (int32 Slot = 1; Slot <= NumSlots; ++Slot)
	{
		const TArray<APurpleDeathSpeaker::FCall> Calls = APurpleDeathSpeaker::PlanCalls(Bodies, Slot, WideCover);
		const TArray<APurpleDeathSpeaker::FCall> Guest = APurpleDeathSpeaker::PlanCalls(Other, Slot, WideCover);
		TestTrue(TEXT("both PCs plan the same"), Calls.Num() == Guest.Num() &&
		         (Calls.IsEmpty() || (Calls[0].Body == Guest[0].Body && Calls[0].Time == Guest[0].Time)));
		NumSilent += Calls.IsEmpty() ? 1 : 0;
		if (Calls.IsEmpty())
		{
			continue;
		}
		++NumCalls;
		TestTrue(TEXT("another one answers"), Calls.Num() == 2 && Calls[1].Body != Calls[0].Body);
		LeastGap = FMath::Min(LeastGap, Calls[0].Time - LastTime);
		LastTime = Calls[0].Time;
	}
	AddInfo(FString::Printf(TEXT("%d minutes: %d calls, %d silent, at least %.0f s apart"), NumSlots, NumCalls, NumSilent, LeastGap));
	TestTrue(TEXT("rare"), NumCalls > NumSlots / 2 && NumSilent > 4);
	TestTrue(TEXT("a small cover is silent"), APurpleDeathSpeaker::PlanCalls(Bodies, 3, 500.f).IsEmpty());

	Bodies[2].NextSurgeTime = 100.f;
	TestEqual(TEXT("normal"), APurpleDeathSpeaker::GetWantedHush(Bodies, 90.f), 1.f);
	TestEqual(TEXT("silent before a surge"), APurpleDeathSpeaker::GetWantedHush(Bodies, 97.f), 0.f);
	Bodies[2].LastSurgeTime = 100.f;
	Bodies[2].NextSurgeTime = 140.f;
	TestEqual(TEXT("silent under the surge"), APurpleDeathSpeaker::GetWantedHush(Bodies, 100.f), 0.f);
	TestEqual(TEXT("and back"), APurpleDeathSpeaker::GetWantedHush(Bodies, 105.f), 1.f);
	return true;
}

#endif
