// Copyright (C) Bas Blokzijl - All rights reserved.

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Components/SlateWrapperTypes.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSettings.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathGrowthSubsystem.h"
#include "RTS_Survival/Environment/PurpleDeathGrowth/PurpleDeathTarget.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawBlightField.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawDeathSite.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawDeathSubsystem.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawBloomFooting.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawGrainBloom.h"
#include "RTS_Survival/Environment/Warsaw/Death/WarsawGrainCargoComponent.h"
#include "RTS_Survival/Navigation/CoverFinder/CoverFinderTypes.h"
#include "RTS_Survival/Utils/CollisionSetup/RTSPlayerCollision.h"
#include "RTS_Survival/Weapons/WeaponData/FRTSWeaponHelpers/FRTSWeaponHelpers.h"
#include "TimerManager.h"

namespace WarsawDeathTests
{
	constexpr float TickSeconds = 0.1f;
	constexpr float ReferenceHit = 221.4f;
	const FVector Road(2000.f, 1000.f, 0.f);
	const FVector FarRoad(-15000.f, 9000.f, 0.f);

	/** A game world with a flat floor, ticked by hand. */
	class FDeathWorld
	{
	public:
		FDeathWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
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
			Growth = World->GetSubsystem<UPurpleDeathGrowthSubsystem>();
			Death = World->GetSubsystem<UWarsawDeathSubsystem>();
			Tuning = NewObject<UWarsawDeathTuning>(World);
			Tuning->BloomClass = AWarsawGrainBloom::StaticClass();
			Death->RegisterTuning(Tuning);
		}

		~FDeathWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		void Run(const float Seconds) const
		{
			for (float Done = 0.f; Done < Seconds; Done += TickSeconds)
			{
				// Timers run once per engine frame.
				++GFrameCounter;
				World->TimeSeconds += TickSeconds;
				World->GetTimerManager().Tick(TickSeconds);
				Growth->Tick(TickSeconds);
			}
		}

		const FWarsawSpill& Last() const { return Death->GetSpills().Last(); }

		UWorld* World = nullptr;
		UPurpleDeathGrowthSubsystem* Growth = nullptr;
		UWarsawDeathSubsystem* Death = nullptr;
		UWarsawDeathTuning* Tuning = nullptr;
	};
}

constexpr EAutomationTestFlags WarsawDeathTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathLifeTest, "RTS.WarsawDeath.LifeOfASpill", WarsawDeathTestFlags)

bool FWarsawDeathLifeTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	TestTrue(TEXT("one truck grows"), Match.Death->SpillGrain(Road + FVector(0.f, 0.f, 150.f)));
	Match.Run(Match.Tuning->WarnSeconds - 1.f);
	TestFalse(TEXT("nothing hurts during the warning"), Match.Growth->IsCovered(Road));
	TestEqual(TEXT("not alive yet"), Match.Death->GetNumLivingBlooms(), 0);
	Match.Run(2.f);
	TestTrue(TEXT("open after the warning"), Match.Growth->IsCovered(Road));
	TestEqual(TEXT("one lives"), Match.Death->GetNumLivingBlooms(), 1);
	const FPurpleDeathBody* const Body = Match.Growth->FindBody(Match.Last().GrowthId);
	TestTrue(TEXT("the growth knows it"), Body != nullptr);
	TestFalse(TEXT("no funnel stands on the road"), Body != nullptr && Body->Organism.IsValid() && not Body->Organism.IsStale()
		&& Body->Organism.Get() != nullptr);
	const FName NoCover = RTSCoverFinderConstants::NoCoverActorTag;
	TestTrue(TEXT("nobody takes cover at the body"), Body != nullptr && Body->Target.IsValid() && Body->Target->ActorHasTag(NoCover));
	TestTrue(TEXT("nobody takes cover at the plates"), Match.Last().Bloom.IsValid() && Match.Last().Bloom->ActorHasTag(NoCover));
	Match.Run(20.f);
	TestTrue(TEXT("covers its reach"), Match.Growth->GetCoveredFraction(Road, 1000.f) > 0.9f);
	TestFalse(TEXT("stops at its reach"), Match.Growth->IsCovered(Road + FVector(1700.f, 0.f, 0.f)));
	Match.Run(Match.Tuning->LifeSeconds - 20.f + 12.f);
	TestEqual(TEXT("starved"), Match.Death->GetNumLivingBlooms(), 0);
	TestEqual(TEXT("the road is clean again"), Match.Growth->GetCoveredFraction(Road, 1200.f), 0.f);
	return true;
}

namespace WarsawDeathTests
{
	// Any unit that can die will do for a truck; a boil needs no Blueprint.
	APurpleDeathTarget* SpawnTruck(const FDeathWorld& Match, const FVector& At, const bool bHasGrain)
	{
		APurpleDeathTarget* const Truck = Match.World->SpawnActor<APurpleDeathTarget>(
			APurpleDeathTarget::GetClassOfKind(EPurpleDeathTargetKind::Boil), FTransform(At));
		Truck->SetHealth(UPurpleDeathGrowthSettings::HitsToHealth(1.f), 1.f);
		UWarsawGrainCargoComponent* const Cargo = NewObject<UWarsawGrainCargoComponent>(Truck);
		Cargo->SetTuning(Match.Tuning);
		Cargo->SetHasGrain(bHasGrain);
		Cargo->RegisterComponent();
		return Truck;
	}

	void Destroy(APurpleDeathTarget& Truck)
	{
		const FDamageEvent Shell = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
		(void)Truck.TakeDamage(ReferenceHit, Shell, nullptr, nullptr);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathLateConvoyTest, "RTS.WarsawDeath.LateTrucksNextConvoy", WarsawDeathTestFlags)

bool FWarsawDeathLateConvoyTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	constexpr float FastestTruckCms = 1000.f;
	constexpr float LeadGuardCm = 4000.f;
	const FDeathWorld Match;
	Match.Death->SetDeathPhase(EWarsawDeathPhase::Pockets, true);
	// A convoy was held up; its three trucks die one after the other just before the next one comes. A fourth survives.
	const FVector Along(1000.f, 0.f, 0.f);
	APurpleDeathTarget* const Trucks[] = {
		SpawnTruck(Match, Road, true), SpawnTruck(Match, Road + Along, true), SpawnTruck(Match, Road - Along, true)};
	(void)SpawnTruck(Match, Road + 4.f * Along, true);
	for (APurpleDeathTarget* const Truck : Trucks)
	{
		Destroy(*Truck);
		Match.Run(3.f);
	}
	TestEqual(TEXT("one spill of three trucks"), Match.Last().NumTrucks, 3);
	Match.Run(25.f);
	TestEqual(TEXT("a survivor of the same convoy does not clear it"), Match.Death->GetNumLivingBlooms(), 1);
	const FVector Start = Road - FVector(40000.f, 0.f, 0.f);
	APurpleDeathTarget* const Next = SpawnTruck(Match, Start, true);
	bool bTouched = false;
	float ClearedAtCm = 0.f;
	for (float Driven = 0.f; Driven < 60000.f; Driven += FastestTruckCms * TickSeconds)
	{
		Next->SetActorLocation(Start + FVector(Driven, 0.f, 0.f));
		Match.Run(TickSeconds);
		const FVector Here = Next->GetActorLocation();
		bTouched |= Match.Growth->IsCovered(Here) || Match.Growth->IsCovered(Here + FVector(LeadGuardCm, 0.f, 0.f));
		const bool bIsClean = Match.Growth->GetCoveredFraction(Road, 1800.f) <= 0.f;
		ClearedAtCm = bIsClean && ClearedAtCm <= 0.f ? FVector::Dist2D(Here, Road) : ClearedAtCm;
	}
	TestTrue(TEXT("the stand-in really drove"), FVector::Dist2D(Next->GetActorLocation(), Start) > 50000.f);
	TestFalse(TEXT("neither the lead guard nor the truck touches growth"), bTouched);
	AddInfo(FString::Printf(TEXT("road clean with the truck %.0f m away"), ClearedAtCm / 100.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathCapturedTruckTest, "RTS.WarsawDeath.CapturedTruckWaits", WarsawDeathTestFlags)

bool FWarsawDeathCapturedTruckTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	const FVector Before = Road + FVector(3000.f, 0.f, 0.f);
	const FVector Beyond = Road - FVector(9000.f, 0.f, 0.f);
	const auto GetWaits = [&Match](const FVector& From, const FVector& Goal)
	{
		return Match.Death->GetIsRoadOvergrown(From, Goal);
	};
	TestFalse(TEXT("free road"), GetWaits(Before, Beyond));
	(void)Match.Death->SpillGrain(Road);
	TestTrue(TEXT("waits while the grain ripens"), GetWaits(Before, Beyond));
	Match.Run(30.f);
	TestTrue(TEXT("waits before the bloom"), GetWaits(Before, Beyond));
	TestFalse(TEXT("not when it drives away from it"), GetWaits(Before, Before + FVector(9000.f, 0.f, 0.f)));
	TestFalse(TEXT("not when it passes at the side"), GetWaits(Before, Before + FVector(0.f, 9000.f, 0.f)));
	TestFalse(TEXT("not from afar"), GetWaits(Road + FVector(9000.f, 0.f, 0.f), Beyond));
	TestFalse(TEXT("inside it drives out"), GetWaits(Road + FVector(500.f, 0.f, 0.f), Beyond));
	Match.Run(80.f);
	TestFalse(TEXT("free again"), GetWaits(Before, Beyond));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathBeforeNextConvoyTest, "RTS.WarsawDeath.GoneBeforeNextConvoy", WarsawDeathTestFlags)

bool FWarsawDeathBeforeNextConvoyTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	Match.Death->SetDeathPhase(EWarsawDeathPhase::Pockets, true);
	// The worst case: the crews scuttle all three trucks, one after the other, and one more dies in the bloom.
	(void)Match.Death->SpillGrain(Road);
	(void)Match.Death->SpillGrain(Road + FVector(900.f, 0.f, 0.f));
	(void)Match.Death->SpillGrain(Road + FVector(1800.f, 0.f, 0.f));
	TestEqual(TEXT("three trucks share one spill"), Match.Death->GetSpills().Num(), 1);
	TestEqual(TEXT("and count"), Match.Last().NumTrucks, 3);
	Match.Run(40.f);
	TestEqual(TEXT("wider than one truck"), Match.Last().ReachCm, 1800.f);
	TestTrue(TEXT("a truck that dies in it feeds it"), Match.Death->SpillGrain(Road + FVector(500.f, 0.f, 0.f), 4));
	TestEqual(TEXT("without a second source"), Match.Death->GetSpills().Num(), 1);
	Match.Run(108.f - 40.f);
	TestEqual(TEXT("clean before 108 s after the first truck"), Match.Growth->GetCoveredFraction(Road, 1800.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathDeadGroundTest, "RTS.WarsawDeath.DeadGroundAndBreach", WarsawDeathTestFlags)

bool FWarsawDeathDeadGroundTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	Match.Death->AddDeadGround(Road, 3000.f);
	TestFalse(TEXT("grain at the player's base stays dead"), Match.Death->SpillGrain(Road + FVector(2000.f, 0.f, 0.f)));
	Match.Run(30.f);
	TestEqual(TEXT("nothing opened"), Match.Death->GetNumBloomsOpened(), 0);
	TestTrue(TEXT("elsewhere it grows"), Match.Death->SpillGrain(FarRoad));
	Match.Run(20.f);
	TestTrue(TEXT("and ripens at the breach"), Match.Death->SpillGrain(FarRoad + FVector(9000.f, 0.f, 0.f)));
	Match.Death->SetDeathPhase(EWarsawDeathPhase::Citadel, false);
	TestFalse(TEXT("after the breach nothing starts"), Match.Death->SpillGrain(FarRoad + FVector(0.f, -9000.f, 0.f)));
	Match.Run(Match.Tuning->LastSecondsAfterStop + 12.f);
	TestEqual(TEXT("what lived starved, what ripened stays dead"), Match.Death->GetNumBloomsOpened(), 1);
	TestEqual(TEXT("the ground is clean"), Match.Growth->GetCoveredFraction(FarRoad, 1200.f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathLimitsTest, "RTS.WarsawDeath.Limits", WarsawDeathTestFlags)

bool FWarsawDeathLimitsTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	constexpr float Apart = 6000.f;
	int32 NumGrowing = 0;
	for (int32 Truck = 0; Truck < 6; ++Truck)
	{
		NumGrowing += Match.Death->SpillGrain(FVector(-15000.f + Truck * Apart, 0.f, 0.f)) ? 1 : 0;
	}
	TestEqual(TEXT("four at a time"), NumGrowing, Match.Tuning->MaxLivingBlooms);
	Match.Death->EndAllBlooms(true);
	// A whole match of losses, one after the other.
	for (int32 Truck = 0; Truck < Match.Tuning->MaxBloomsPerMatch + 4; ++Truck)
	{
		(void)Match.Death->SpillGrain(FarRoad);
		Match.Run(Match.Tuning->WarnSeconds + 1.f);
		Match.Death->EndAllBlooms(true);
		Match.Run(12.f);
	}
	TestEqual(TEXT("never more than the growth code has room for"), Match.Death->GetNumBloomsOpened(),
	          Match.Tuning->MaxBloomsPerMatch);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathShotTest, "RTS.WarsawDeath.Hits", WarsawDeathTestFlags)

bool FWarsawDeathShotTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	(void)Match.Death->SpillGrain(Road);
	Match.Run(20.f);
	const FDamageEvent Shell = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	const int32 NumHits = FMath::RoundToInt(Match.Tuning->BloomHits);
	for (int32 Hit = 1; Hit <= NumHits; ++Hit)
	{
		TestEqual(FString::Printf(TEXT("alive before hit %d"), Hit), Match.Death->GetNumLivingBlooms(), 1);
		const FPurpleDeathBody* const Body = Match.Growth->FindBody(Match.Last().GrowthId);
		if (Body != nullptr && Body->Target.IsValid())
		{
			(void)Body->Target->TakeDamage(ReferenceHit, Shell, nullptr, nullptr);
		}
		Match.Run(TickSeconds);
	}
	TestEqual(TEXT("dead after the last"), Match.Death->GetNumLivingBlooms(), 0);
	TestTrue(TEXT("and marked"), Match.Last().State == EWarsawSpillState::Withered);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathSiteTest, "RTS.WarsawDeath.Sites", WarsawDeathTestFlags)

bool FWarsawDeathSiteTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	const auto SpawnSite = [&Match](const FVector& At, const EWarsawDeathPhase OpensIn, const float Reach, const float Front)
	{
		AWarsawDeathSite* const Site = Match.World->SpawnActorDeferred<AWarsawDeathSite>(
			AWarsawDeathSite::StaticClass(), FTransform(At));
		Site->Setup(Match.Tuning, OpensIn, Reach, Front);
		Site->FinishSpawning(FTransform(At));
		return Site;
	};
	(void)SpawnSite(Road, EWarsawDeathPhase::Praga, 900.f, 90.f);
	(void)SpawnSite(FarRoad, EWarsawDeathPhase::Vistula, 2000.f, 0.6f);
	Match.Run(30.f);
	TestTrue(TEXT("the first truck is alive from the start"), Match.Growth->IsCovered(Road + FVector(700.f, 0.f, 0.f)));
	TestFalse(TEXT("the barge waits"), Match.Growth->IsCovered(FarRoad));
	TestEqual(TEXT("sites are no truck blooms"), Match.Death->GetNumLivingBlooms(), 0);
	// Skip-forward to the pockets: the barge has to look as if it crept for minutes.
	Match.Death->SetDeathPhase(EWarsawDeathPhase::Pockets, true);
	Match.Run(15.f);
	TestTrue(TEXT("the barge caught up"), Match.Growth->GetCoveredFraction(FarRoad, 1700.f) > 0.9f);
	Match.Death->EndAllBlooms(false);
	Match.Death->SetDeathPhase(EWarsawDeathPhase::Citadel, false);
	Match.Run(30.f);
	TestTrue(TEXT("sites outlive the trucks' blooms"), Match.Growth->IsCovered(Road) && Match.Growth->IsCovered(FarRoad));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathCargoTest, "RTS.WarsawDeath.Cargo", WarsawDeathTestFlags)

bool FWarsawDeathCargoTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	const FDamageEvent Shell = FRTSWeaponHelpers::MakeBasicDamageEvent(ERTSDamageType::Kinetic);
	APurpleDeathTarget* const Empty = SpawnTruck(Match, FarRoad, false);
	(void)Empty->TakeDamage(ReferenceHit, Shell, nullptr, nullptr);
	TestEqual(TEXT("an empty truck spills nothing"), Match.Death->GetSpills().Num(), 0);
	APurpleDeathTarget* const Full = SpawnTruck(Match, Road, true);
	(void)Full->TakeDamage(ReferenceHit, Shell, nullptr, nullptr);
	TestEqual(TEXT("a full one spills once"), Match.Death->GetSpills().Num(), 1);
	Match.Run(Match.Tuning->WarnSeconds + 1.f);
	TestTrue(TEXT("and it grows"), Match.Growth->IsCovered(Road));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathFieldTest, "RTS.WarsawDeath.BlightField", WarsawDeathTestFlags)

bool FWarsawDeathFieldTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	AWarsawBlightField* const Field = Match.World->SpawnActor<AWarsawBlightField>();
	const float First = Field->GetBlight();
	Match.Death->SetDeathPhase(EWarsawDeathPhase::Pockets, false);
	TestTrue(TEXT("the mission's stage reaches the fields"), IWarsawStateful::Execute_GetWarsawState(Field) == 2);
	TestTrue(TEXT("they get blacker"), Field->GetBlight() > First);
	Match.Death->SetDeathPhase(EWarsawDeathPhase::Citadel, true);
	TestEqual(TEXT("black at the end"), Field->GetBlight(), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathPlotTest, "RTS.WarsawDeath.TrialPlot", WarsawDeathTestFlags)

bool FWarsawDeathPlotTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	const AWarsawBlightField* const Default = GetDefault<AWarsawBlightField>();
	TestTrue(TEXT("a plain field has no lanes"), Default->GetPlot() == nullptr);
	UClass* const FieldClass = LoadClass<AWarsawBlightField>(
		nullptr, TEXT("/Game/RTS_Survival/Blueprints/Environment/Warsaw/Death/BP_WAR_DEA_TrialWheat.BP_WAR_DEA_TrialWheat_C"));
	if (not TestNotNull(TEXT("the trial field"), FieldClass))
	{
		return false;
	}
	const AWarsawBlightField* const Field = Match.World->SpawnActor<AWarsawBlightField>(FieldClass);
	const int32 NumLying = Field->GetNumPlants() - Field->GetNumStandingPlants();
	TestTrue(TEXT("most plants stand"), Field->GetNumStandingPlants() > Field->GetNumPlants() / 2);
	TestTrue(TEXT("some lie flat from the start"), NumLying > Field->GetNumPlants() / 20);
	UWarsawTrialPlot* const Plot = Field->GetPlot();
	if (not TestNotNull(TEXT("the plot"), Plot) || not TestTrue(TEXT("stakes all round"), Plot->GetNumStakes() >= 12))
	{
		return false;
	}
	Plot->PushOver(3, FVector::XAxisVector);
	Plot->PushOver(3, FVector::YAxisVector);
	TestEqual(TEXT("a stake falls once"), Plot->GetNumFallenStakes(), 1);
	return true;
}

namespace WarsawDeathTests
{
	struct FCoverCount
	{
		int32 NumCells = 0;
		int32 NumLow = 0;
		float LowestCm = MAX_flt;
	};

	// Runs askew through the 7 m round the middle, where the growth reads only one street level.
	void AddKerb(const FDeathWorld& Match, const FVector& Place, const float HeightCm)
	{
		AActor* const Kerb = Match.World->SpawnActor<AActor>();
		UBoxComponent* const Box = NewObject<UBoxComponent>(Kerb);
		Kerb->SetRootComponent(Box);
		Box->SetBoxExtent(FVector(1500.f, 200.f, HeightCm));
		Box->SetWorldLocationAndRotation(Place + FVector(400.f, 0.f, 0.f), FRotator(0.f, 65.f, 0.f));
		Box->SetCollisionObjectType(ECC_WorldStatic);
		Box->SetCollisionResponseToAllChannels(ECR_Block);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Box->RegisterComponent();
	}

	// The thinnest cover is 6 cm over the height of its cell; a drawn pavement lies 14 cm over the ground.
	FCoverCount CountCover(const FDeathWorld& Match, const FVector& Place)
	{
		constexpr float LeastLiftCm = 14.f - 6.f;
		const FPurpleDeathField& Field = Match.Growth->GetField();
		FPurpleDeathTerrainProbe Probe;
		Probe.SetWorld(Match.World);
		FCoverCount Count;
		for (int32 Index = 0; Index < 11 * 11; ++Index)
		{
			const FVector2D Near = FVector2D(Place) + FVector2D(Index % 11 - 5, Index / 11 - 5) * PurpleDeath::CellCm;
			const FVector Cell((FVector2D(FMath::FloorToFloat(Near.X / PurpleDeath::CellCm), FMath::FloorToFloat(Near.Y / PurpleDeath::CellCm)) + 0.5f) *
				PurpleDeath::CellCm, 0.f);
			if (not Match.Growth->IsCovered(Cell))
			{
				continue;
			}
			const float Lift = Field.GetCell(Field.FindCell(FVector2D(Cell))).Height - Probe.GetGroundAt(Cell);
			++Count.NumCells;
			Count.NumLow += Lift < LeastLiftCm ? 1 : 0;
			Count.LowestCm = FMath::Min(Count.LowestCm, Lift);
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathPavementTest, "RTS.WarsawDeath.OverPavement", WarsawDeathTestFlags)

bool FWarsawDeathPavementTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	constexpr float KerbCm = 15.f;
	AddKerb(Match, Road, KerbCm);
	AddKerb(Match, FarRoad, KerbCm);
	// The same place twice: a bloom with its plates, and the bare growth without them.
	(void)Match.Death->SpillGrain(Road);
	(void)Match.Growth->OpenNest(TEXT("Bare"), FarRoad, 1200.f, 200.f);
	Match.Run(Match.Tuning->WarnSeconds + 20.f);
	const AWarsawGrainBloom* const Bloom = Match.Death->GetSpills()[0].Bloom.Get();
	if (not TestNotNull(TEXT("bloom"), Bloom))
	{
		return false;
	}
	const FPurpleDeathBody* const Body = Match.Growth->FindBody(Match.Death->GetSpills()[0].GrowthId);
	const bool bHasTarget = Body != nullptr && Body->Target.IsValid();
	TestTrue(TEXT("the plates lift the street level"), Body != nullptr && Body->Location.Z > KerbCm);
	TestTrue(TEXT("the target still starts under the road"), bHasTarget && Body->Target->GetComponentsBoundingBox().Min.Z < Road.Z - 10.f);
	const FCoverCount With = CountCover(Match, Road);
	const FCoverCount Without = CountCover(Match, FarRoad);
	AddInfo(FString::Printf(TEXT("cells under a pavement of 14 cm: %d of %d with plates, %d of %d without; lowest lift %.0f and %.0f cm"),
	                        With.NumLow, With.NumCells, Without.NumLow, Without.NumCells, With.LowestCm, Without.LowestCm));
	TestTrue(TEXT("the growth covers both places"), With.NumCells > 60 && Without.NumCells > 60);
	TestEqual(TEXT("with plates: cells where a pavement shows"), With.NumLow, 0);
	TestTrue(TEXT("without plates: a pavement shows nearly everywhere"), Without.NumLow > Without.NumCells * 3 / 4);
	// Vehicles, shots and the camera ask channels, not object types.
	int32 NumHits = 0;
	for (const ECollisionChannel Channel : {ECC_WorldStatic, ECC_WorldDynamic, ECC_Visibility, ECC_Camera, ECC_Pawn, ECC_Vehicle})
	{
		NumHits += Bloom->GetFooting()->GetCollisionResponseToChannel(Channel) != ECR_Ignore ? 1 : 0;
	}
	TestEqual(TEXT("channels that notice the plates"), NumHits, 0);
	AddInfo(FString::Printf(TEXT("%d plates laid, longest step %.3f ms"), Bloom->GetFooting()->GetNumLaid(),
	                        Bloom->GetFooting()->GetLongestStepMs()));
	return true;
}

namespace WarsawDeathTests
{
	enum class EPlatesEnd : uint8 { AllRead, StoppedWhileRipening, BurntAtOnce, Destroyed, InstantEnd };

	// Found as the growth finds them: a search by object type over the whole place.
	int32 CountPlates(const FDeathWorld& Match)
	{
		TArray<FOverlapResult> Found;
		(void)Match.World->OverlapMultiByObjectType(Found, Road, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
		                                            FCollisionShape::MakeBox(FVector(3000.f, 3000.f, 500.f)));
		return Found.FilterByPredicate([](const FOverlapResult& Hit)
		{
			return Cast<UWarsawBloomFooting>(Hit.GetComponent()) != nullptr;
		}).Num();
	}

	void EndBloom(const FDeathWorld& Match, const EPlatesEnd End)
	{
		const FWarsawSpill& Spill = Match.Death->GetSpills()[0];
		switch (End)
		{
		case EPlatesEnd::AllRead:
			Match.Run(25.f);
			return;
		case EPlatesEnd::StoppedWhileRipening:
			Match.Death->EndAllBlooms(false);
			return;
		case EPlatesEnd::BurntAtOnce:
			Match.World->GetSubsystem<UPurpleDeathGrowthSubsystem>()->KillGrowth(Spill.GrowthId);
			Match.Run(0.5f);
			return;
		case EPlatesEnd::Destroyed:
			(void)Spill.Bloom->Destroy();
			return;
		case EPlatesEnd::InstantEnd:
			Match.Death->EndAllBlooms(true);
			return;
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathLaterBloomsTest, "RTS.WarsawDeath.LaterBloomsSeePlates", WarsawDeathTestFlags)

bool FWarsawDeathLaterBloomsTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	constexpr float KerbCm = 15.f;
	constexpr int32 NumBlooms = 16;
	AddKerb(Match, Road, KerbCm);
	IConsoleVariable* const Check = IConsoleManager::Get().FindConsoleVariable(TEXT("WAR.Death.CheckNumbers"));
	int32 NumLifted[2] = {0, 0};
	for (int32 Index = 0; Index < NumBlooms; ++Index)
	{
		const int32 bChecks = Index % 2;
		Check->Set(bChecks != 0, ECVF_SetByConsole);
		(void)Match.Death->SpillGrain(Road);
		Match.Run(Match.Tuning->WarnSeconds + 1.f);
		const FPurpleDeathBody* const Body = Match.Growth->FindBody(Match.Last().GrowthId);
		NumLifted[bChecks] += Body != nullptr && Body->Location.Z > KerbCm ? 1 : 0;
		Match.Death->EndAllBlooms(true);
		Match.Run(20.f);
		// Frees the numbers of the destroyed funnels for the next actors.
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}
	Check->Set(true, ECVF_SetByConsole);
	AddInfo(FString::Printf(TEXT("blooms whose plates the growth saw: %d of %d with the check of numbers, %d of %d without"),
	                        NumLifted[1], NumBlooms / 2, NumLifted[0], NumBlooms / 2));
	TestEqual(TEXT("blooms whose plates the growth saw"), NumLifted[1], NumBlooms / 2);
	return true;
}

namespace WarsawDeathTests
{
	/** @return What a shot of the human player meets first. */
	const AActor* FindFirstHit(const FDeathWorld& Match, const FVector& From, const FVector& To)
	{
		FHitResult Hit;
		(void)Match.World->LineTraceSingleByChannel(Hit, From, To, FRTSPlayerCollision::GetWeaponTraceChannel(RTSPlayers::HumanPlayer));
		return Hit.GetActor();
	}

	AActor* AddWall(const FDeathWorld& Match, const FVector& Middle)
	{
		AActor* const Wall = Match.World->SpawnActor<AActor>();
		UBoxComponent* const Box = NewObject<UBoxComponent>(Wall);
		Wall->SetRootComponent(Box);
		Box->SetBoxExtent(FVector(10.f, 800.f, 300.f));
		Box->SetWorldLocation(Middle);
		Box->SetCollisionObjectType(ECC_WorldStatic);
		Box->SetCollisionResponseToAllChannels(ECR_Block);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Box->RegisterComponent();
		return Wall;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathLowFlamesTest, "RTS.WarsawDeath.LowFlamesMeetTheTarget", WarsawDeathTestFlags)

bool FWarsawDeathLowFlamesTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const FDeathWorld Match;
	// Lifts the street level; only its far end lies near, away from the lines that are tried.
	AddKerb(Match, Road + FVector(0.f, 200.f, 0.f), 15.f);
	(void)Match.Death->SpillGrain(Road);
	Match.Run(Match.Tuning->WarnSeconds + 1.f);
	const FPurpleDeathBody* const Body = Match.Growth->FindBody(Match.Last().GrowthId);
	if (not TestTrue(TEXT("a target stands"), Body != nullptr && Body->Target.IsValid()))
	{
		return false;
	}
	const APurpleDeathTarget* const Target = Body->Target.Get();
	TestTrue(TEXT("the street level is lifted"), Body->Location.Z > 15.f);
	// As the flame weapon looks: level, and 20 cm lower per metre. From the side of -X, where the road is flat.
	constexpr float Range = 790.f;
	for (const float Height : {54.f, 65.f, 114.f})
	{
		for (const float Side : {-250.f, 0.f, 250.f})
		{
			const FVector Muzzle = Road + FVector(-330.f - 340.f, Side, Height);
			const FVector End = Muzzle + FVector(Range, 0.f, 0.f);
			const FString Who = FString::Printf(TEXT("muzzle %.0f cm high, %.0f cm aside: "), Height, Side);
			TestTrue(Who + TEXT("level flame"), FindFirstHit(Match, Muzzle, End) == Target);
			TestTrue(Who + TEXT("low flame"), FindFirstHit(Match, Muzzle, End - FVector(0.f, 0.f, Range * 0.2f)) == Target);
		}
	}
	// A wall that stands closer to the target than the rim reaches still stops a tank at every height it aims at.
	const AActor* const Wall = AddWall(Match, Road + FVector(-370.f, 0.f, 0.f));
	TArray<FVector> Aims;
	Target->GetAimOffsetPoints(Aims);
	for (const FVector& Aim : Aims)
	{
		const FVector Goal = Target->GetActorLocation() + Aim;
		TestTrue(FString::Printf(TEXT("the wall stops a shell at %.0f cm"), Goal.Z),
		         FindFirstHit(Match, Road + FVector(-3200.f, 0.f, 200.f), Goal) == Wall);
	}
	int32 NumBoxes = 0;
	Target->ForEachComponent<UBoxComponent>(false, [&NumBoxes](const UBoxComponent* Box)
	{
		++NumBoxes;
		(void)Box;
	});
	TestEqual(TEXT("the target and its rim"), NumBoxes, 2);
	TestTrue(TEXT("nobody takes cover at either"), Target->ActorHasTag(RTSCoverFinderConstants::NoCoverActorTag));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWarsawDeathPlatesGoTest, "RTS.WarsawDeath.PlatesGo", WarsawDeathTestFlags)

bool FWarsawDeathPlatesGoTest::RunTest(const FString& Parameters)
{
	using namespace WarsawDeathTests;
	const TPair<EPlatesEnd, const TCHAR*> Ends[] = {
		{EPlatesEnd::AllRead, TEXT("read by the growth")}, {EPlatesEnd::StoppedWhileRipening, TEXT("stopped while the grain ripens")},
		{EPlatesEnd::BurntAtOnce, TEXT("burnt right after opening")}, {EPlatesEnd::Destroyed, TEXT("bloom actor destroyed")},
		{EPlatesEnd::InstantEnd, TEXT("mission ends all blooms at once")}};
	for (const TPair<EPlatesEnd, const TCHAR*>& End : Ends)
	{
		const FDeathWorld Match;
		(void)Match.Death->SpillGrain(Road);
		const bool bIsOpenFirst = End.Key == EPlatesEnd::AllRead || End.Key == EPlatesEnd::BurntAtOnce;
		Match.Run(Match.Tuning->WarnSeconds + (bIsOpenFirst ? 0.5f : -0.5f));
		const int32 NumBefore = CountPlates(Match);
		TestTrue(FString::Printf(TEXT("%s: plates lie there first"), End.Value), NumBefore > 50);
		EndBloom(Match, End.Key);
		const int32 NumAfter = CountPlates(Match);
		TestEqual(FString::Printf(TEXT("%s: plates left"), End.Value), NumAfter, 0);
		AddInfo(FString::Printf(TEXT("%s: %d plates before, %d after"), End.Value, NumBefore, NumAfter));
	}
	TWeakObjectPtr<const UWarsawBloomFooting> Left;
	{
		const FDeathWorld Match;
		(void)Match.Death->SpillGrain(Road);
		Match.Run(Match.Tuning->WarnSeconds - 0.5f);
		Left = Match.Death->GetSpills()[0].Bloom->GetFooting();
		TestTrue(TEXT("map left: plates lie there first"), Left->GetInstanceCount() > 50);
	}
	TestFalse(TEXT("map left: the plates are out of the world"), Left.IsValid() && (Left->IsRegistered() || Left->IsPhysicsStateCreated()));
	return true;
}

#endif
