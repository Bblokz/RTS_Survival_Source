// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTuning.h"
#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "UObject/UnrealType.h"

namespace PurpleDeathTuningTests
{
	const FName Nest(TEXT("Nest_Arc"));

	class FGrowthWorld
	{
	public:
		FGrowthWorld()
		{
			M_World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(M_World);
			AActor* const Floor = M_World->SpawnActor<AActor>();
			UBoxComponent* const Slab = NewObject<UBoxComponent>(Floor);
			Floor->SetRootComponent(Slab);
			Slab->SetBoxExtent(FVector(20000.f, 20000.f, 100.f));
			Slab->SetWorldLocation(FVector(0.f, 0.f, -100.f));
			Slab->SetCollisionObjectType(ECC_WorldStatic);
			Slab->SetCollisionResponseToAllChannels(ECR_Block);
			Slab->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Slab->RegisterComponent();
			M_World->InitializeActorsForPlay(FURL());
			M_World->SetBegunPlay(true);
			Growth = M_World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
		}

		~FGrowthWorld()
		{
			M_World->DestroyWorld(false);
			GEngine->DestroyWorldContext(M_World);
		}

		/** @return Health of a new nest without roots. */
		float OpenNest() const
		{
			constexpr float ReachCm = 4000.f;
			constexpr float FrontCmPerSecond = 50.f;
			(void)Growth->OpenNest(Nest, FVector::ZeroVector, ReachCm, FrontCmPerSecond);
			const FPurpleDeathBody* const Body = Growth->FindBody(Nest);
			return Body != nullptr && Body->Target.IsValid() ? Body->Target->GetMaxHealth() : 0.f;
		}

		UPurpleDeathGrowthSubsystem* Growth = nullptr;

	private:
		UWorld* M_World = nullptr;
	};

	/** @brief Names every property in which two structs differ. */
	template <typename T>
	void CollectDifferences(const TCHAR* const What, const T& Left, const T& Right, TArray<FString>& Out)
	{
		for (TFieldIterator<FProperty> Property(T::StaticStruct()); Property; ++Property)
		{
			if (Property->Identical_InContainer(&Left, &Right))
			{
				continue;
			}
			FString LeftText;
			FString RightText;
			Property->ExportTextItem_InContainer(LeftText, &Left, nullptr, nullptr, PPF_None);
			Property->ExportTextItem_InContainer(RightText, &Right, nullptr, nullptr, PPF_None);
			Out.Add(FString::Printf(TEXT("%s.%s: %s, not %s"), What, *Property->GetName(), *LeftText, *RightText));
		}
	}

	TArray<FString> CollectDifferences(const FPurpleDeathBalance& Left, const FPurpleDeathBalance& Right)
	{
		TArray<FString> Differences;
		CollectDifferences(TEXT("NewToRTS"), Left.NewToRTS, Right.NewToRTS, Differences);
		CollectDifferences(TEXT("Normal"), Left.Normal, Right.Normal, Differences);
		CollectDifferences(TEXT("Hard"), Left.Hard, Right.Hard, Differences);
		CollectDifferences(TEXT("Brutal"), Left.Brutal, Right.Brutal, Differences);
		CollectDifferences(TEXT("Spines"), Left.Spines, Right.Spines, Differences);
		CollectDifferences(TEXT("Swallow"), Left.Swallow, Right.Swallow, Differences);
		CollectDifferences(TEXT("Cover"), Left.Cover, Right.Cover, Differences);
		return Differences;
	}
}

constexpr EAutomationTestFlags PurpleDeathTuningTestFlags =
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathTuningSameTest, "RTS.PurpleDeath.Tuning.SameAsSettings", PurpleDeathTuningTestFlags)

// A new asset changes nothing. Whoever changes the project settings on purpose changes the constructor of the asset too, or this test.
bool FPurpleDeathTuningSameTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathTuningTests;
	const FPurpleDeathBalance Settings = FPurpleDeathBalance::FromSettings();
	const FPurpleDeathBalance Untouched = NewObject<UPurpleDeathTuning>()->MakeBalance();
	for (const FString& Difference : CollectDifferences(Untouched, Settings))
	{
		AddError(Difference);
	}
	TestEqual(TEXT("New to RTS has its own mother nest"), Untouched.GetDifficulty(ERTSGameDifficulty::NewToRTS).HeartHits, 176.f);
	TestEqual(TEXT("Normal"), Untouched.GetDifficulty(ERTSGameDifficulty::Normal).HeartHits, 240.f);
	TestEqual(TEXT("Hard"), Untouched.GetDifficulty(ERTSGameDifficulty::Hard).HeartHits, 288.f);
	TestEqual(TEXT("Brutal"), Untouched.GetDifficulty(ERTSGameDifficulty::Brutal).HeartHits, 336.f);
	TestEqual(TEXT("Ironman is Brutal"), Untouched.GetDifficulty(ERTSGameDifficulty::Ironman).HeartHits, 336.f);
	TestEqual(TEXT("a swallowed vehicle heals as before"), Untouched.Swallow.HealShare, 0.05f);
	const FPurpleDeathVehiclePace Pace = Untouched.Swallow.GetPace();
	for (const EPurpleDeathVehicleSize Size : {EPurpleDeathVehicleSize::Light, EPurpleDeathVehicleSize::Medium, EPurpleDeathVehicleSize::Heavy})
	{
		TestEqual(TEXT("swallowed in the time of a map without an asset"), Pace.GetStandingSeconds(Size),
		          FPurpleDeathVehicleClock::GetStandingSeconds(Size));
	}
	TestEqual(TEXT("driving too"), Pace.DrivingRate, FPurpleDeathVehiclePace().DrivingRate);
	TestEqual(TEXT("and outside"), Pace.RecoverRate, FPurpleDeathVehiclePace().RecoverRate);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathTuningMultipliersTest, "RTS.PurpleDeath.Tuning.Multipliers", PurpleDeathTuningTestFlags)

bool FPurpleDeathTuningMultipliersTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathTuningTests;
	constexpr float Exact = 0.01f;
	const auto GetHealth = [](const float Hits) { return UPurpleDeathGrowthSettings::HitsToHealth(Hits); };
	UPurpleDeathTuning* const Tuning = NewObject<UPurpleDeathTuning>();
	const FPurpleDeathBalance Before = Tuning->MakeBalance();
	const FString Stamp = Tuning->Describe();
	Tuning->NestHealth = 0.5f;
	Tuning->MotherNestHealth = 2.f;
	Tuning->HealingPerSwallowedVehicle = 0.5f;
	Tuning->TimeUntilSwallowed = 2.f;
	Tuning->SpineDamage = 1.5f;
	Tuning->NumberOfSpines = 0.5f;
	const FPurpleDeathBalance After = Tuning->MakeBalance();
	TestNotEqual(TEXT("the log tells them apart"), Tuning->Describe(), Stamp);
	for (const ERTSGameDifficulty Level : {ERTSGameDifficulty::NewToRTS, ERTSGameDifficulty::Normal, ERTSGameDifficulty::Hard, ERTSGameDifficulty::Brutal})
	{
		const FPurpleDeathDifficulty& Old = Before.GetDifficulty(Level);
		const FPurpleDeathDifficulty& New = After.GetDifficulty(Level);
		TestEqual(TEXT("half the health of a nest"), GetHealth(New.NestHits), 0.5f * GetHealth(Old.NestHits), Exact);
		TestEqual(TEXT("double the health of the mother nest"), GetHealth(New.HeartHits), 2.f * GetHealth(Old.HeartHits), Exact);
		TestEqual(TEXT("damage of the spines"), New.SpineDamageMlt, 1.5f * Old.SpineDamageMlt, Exact);
		TestEqual(TEXT("number of spines"), New.SpineNumberMlt, 0.5f * Old.SpineNumberMlt, Exact);
		TestEqual(TEXT("the roots stay"), New.RootSpines, Old.RootSpines);
	}
	TestEqual(TEXT("half the healing"), After.Swallow.HealShare, 0.025f, Exact * 0.01f);
	FPurpleDeathVehicleClock Clock;
	Clock.Size = EPurpleDeathVehicleSize::Medium;
	Clock.Pace = After.Swallow.GetPace();
	Clock.SetState(EPurpleDeathVehicleState::Standing, 0.f);
	TestEqual(TEXT("a medium tank is half gone after its old time"), Clock.GetShare(45.f), 0.5f, Exact);
	TestEqual(TEXT("and lost after twice that"), Clock.GetShare(90.f), 1.f, Exact);
	Tuning->HealingPerSwallowedVehicle = 1000.f;
	Tuning->TimeUntilSwallowed = 0.f;
	Tuning->NumberOfSpines = 1000.f;
	const FPurpleDeathBalance Wild = Tuning->MakeBalance();
	TestEqual(TEXT("never more than full health"), Wild.Swallow.HealShare, 1.f);
	TestTrue(TEXT("never at once"), Wild.Swallow.LightSeconds >= 1.f);
	TestTrue(TEXT("never more spines than the panel allows"), Wild.Normal.SpineNumberMlt <= 3.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathTuningGrowthTest, "RTS.PurpleDeath.Tuning.Growth", PurpleDeathTuningTestFlags)

bool FPurpleDeathTuningGrowthTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathTuningTests;
	constexpr float Exact = 1.f;
	FPurpleDeathDifficulty& Normal = GetMutableDefault<UPurpleDeathGrowthSettings>()->Normal;
	const float Today = UPurpleDeathGrowthSettings::HitsToHealth(Normal.NestHits);
	TestEqual(TEXT("without an asset a nest is as in the project settings"), FGrowthWorld().OpenNest(), Today, Exact);

	UPurpleDeathTuning* const Tuning = NewObject<UPurpleDeathTuning>();
	Tuning->NestHealth = 2.f;
	{
		const FGrowthWorld Map;
		Map.Growth->SetTuning(Tuning);
		// The match has read it: only the next one sees this.
		Tuning->NestHealth = 5.f;
		TestEqual(TEXT("with an asset it is as in the asset"), Map.OpenNest(), 2.f * Today, Exact);
		Map.Growth->Tick(0.1f);
		TestEqual(TEXT("and stays so"), Map.Growth->GetBalance().Normal.NestHits, 19.5f, 0.01f);
	}
	{
		const TGuardValue<float> Tougher(Normal.NestHits, Normal.NestHits + 10.f);
		TestEqual(TEXT("a change of the project settings counts without an asset"), FGrowthWorld().OpenNest(),
		          UPurpleDeathGrowthSettings::HitsToHealth(Normal.NestHits), Exact);
		const FGrowthWorld Map;
		Map.Growth->SetTuning(NewObject<UPurpleDeathTuning>());
		TestEqual(TEXT("and not with one"), Map.OpenNest(), Today, Exact);
	}
	AddExpectedError(TEXT("The tuning asset of this map is missing"), EAutomationExpectedErrorFlags::Contains, 1);
	const FGrowthWorld Map;
	Map.Growth->SetTuning(nullptr);
	TestEqual(TEXT("a missing asset is reported and changes nothing"), Map.OpenNest(), Today, Exact);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurpleDeathTuningParisTest, "RTS.PurpleDeath.Tuning.ParisAsset", PurpleDeathTuningTestFlags)

/** The owner changes this asset, so other values are no error: they are only named. -PurpleDeathTuningUntouched proves a new one. */
bool FPurpleDeathTuningParisTest::RunTest(const FString& Parameters)
{
	using namespace PurpleDeathTuningTests;
	const UPurpleDeathTuning* const Tuning = UCoopParisData::Load()->NestTuning;
	if (not TestNotNull(TEXT("DA_CoopParis names its tuning asset"), Tuning))
	{
		return false;
	}
	const bool bMustBeUntouched = FParse::Param(FCommandLine::Get(), TEXT("PurpleDeathTuningUntouched"));
	const FPurpleDeathBalance Paris = Tuning->MakeBalance();
	for (const FString& Difference : CollectDifferences(Paris, FPurpleDeathBalance::FromSettings()))
	{
		bMustBeUntouched ? AddError(Difference) : AddInfo(TEXT("changed by the owner: ") + Difference);
	}
	AddInfo(Tuning->GetPathName() + TEXT(" ") + Tuning->Describe());
	TestTrue(TEXT("a nest can be killed"), Paris.Normal.NestHits > 0.f && Paris.Spines.RootShield * Paris.Normal.RootSpines >= 0.f);
	TestTrue(TEXT("a vehicle is stuck only after it was caught"), Paris.Swallow.SlowedShare > PurpleDeathDevour::CaughtShare);
	return true;
}

#endif
