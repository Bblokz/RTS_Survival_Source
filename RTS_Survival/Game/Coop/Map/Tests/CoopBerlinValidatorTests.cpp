#include "../CoopBerlinBindings.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Enemy/SupplyPointResponse/EnemySupplyPointResponse.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "UObject/UnrealType.h"

namespace CoopBerlinFixtures
{
	static void Expect(FAutomationTestBase& Test, const TArray<FString>& Problems, const FString& Prefix)
	{
		Test.TestTrue(Prefix, Problems.ContainsByPredicate([&Prefix](const FString& Problem)
		{
			return Problem.StartsWith(Prefix);
		}));
	}

	static void BrokenRoutes(UCoopBerlinMap& Map)
	{
		constexpr double OutsideCm = 5000;
		auto& Route = Map.Routes.AddDefaulted_GetRef();
		Route.Id = TEXT("Truck1");
		Route.Legs.Add(FVector::ZeroVector);
		Route.Legs.Add(FVector(OutsideCm));
		auto& Duplicate = Map.Routes.AddDefaulted_GetRef();
		Duplicate.Id = TEXT("Truck1");
		Map.Stages.AddDefaulted();
		Map.Cues.AddDefaulted();
		auto* Encounter = NewObject<UCoopEncounterData>();
		Encounter->Content.Rows.AddDefaulted_GetRef().Recipe.Source = TEXT("NoSuchSource");
		Map.Encounters.Add(Encounter);
	}

	static void Link(ACoopBerlinBindings& Root, UCoopBerlinMap& Map, const FName Key, AActor* Target)
	{
		auto& Binding = Root.Links.AddDefaulted_GetRef();
		Binding.Key = Key;
		Binding.Target = Target;
		auto& Rule = Map.Rules.AddDefaulted_GetRef();
		Rule.Key = Key;
		Rule.ActorClass = AActor::StaticClass();
	}

	static void Placements(FAutomationTestBase& Test, UWorld& World, ACoopBerlinBindings& Root,
		UCoopBerlinMap& Map)
	{
		const auto* Id = FindFProperty<FNameProperty>(AEnemyWaveSpawner::StaticClass(), TEXT("SpawnerId"));
		auto* First = World.SpawnActor<AEnemyWaveSpawner>();
		auto* Other = World.SpawnActor<AEnemyWaveSpawner>();
		if (not Id || not First || not Other)
		{
			Test.AddError(TEXT("Cannot construct duplicate spawners"));
			return;
		}
		const FName Key(TEXT("RT_AttackWaves"));
		Id->SetPropertyValue_InContainer(First, Key);
		Id->SetPropertyValue_InContainer(Other, Key);
		constexpr uint8 Guest = 2;
		Other->EnemyPlayer = Guest;
		Link(Root, Map, Key, First);
		Other->Tags.Add(TEXT("Coop.Bindings"));
		auto* Component = NewObject<URTSComponent>(Other);
		Other->AddInstanceComponent(Component);
		const auto* Owner = FindFProperty<FByteProperty>(Component->GetClass(), TEXT("OwningPlayer"));
		if (Owner)
		{
			Owner->SetPropertyValue_InContainer(Component, Guest);
		}
		World.SpawnActor<AEnemySupplyPointResponse>();
	}

	static void BrokenLevel(FAutomationTestBase& Test, UWorld& World, ACoopBerlinBindings& Root)
	{
		FCoopEncounterProvider Provider;
		Expect(Test, FCoopMapValidator::InspectAll(World, Provider), TEXT("MissingMapDefinition"));
		auto* Map = NewObject<UCoopBerlinMap>();
		Root.Definition = Map;
		const auto Empty = FCoopMapValidator::InspectAll(World, Provider);
		Expect(Test, Empty, TEXT("InvalidBounds"));
		Expect(Test, Empty, TEXT("CueCount"));
		constexpr double HalfSideCm = 100;
		Map->Bounds = FBox(FVector(-HalfSideCm), FVector(HalfSideCm));
		BrokenRoutes(*Map);
		Link(Root, *Map, TEXT("Coop.Bindings"), &Root);
		Link(Root, *Map, TEXT("Coop.Manager"), &Root);
		Link(Root, *Map, TEXT("AirPatrol_South"), World.SpawnActor<AActor>());
		Placements(Test, World, Root, *Map);
		Root.Links.AddDefaulted();
		const auto Problems = FCoopMapValidator::InspectAll(World, Provider);
		for (const TCHAR* Prefix : {
			TEXT("BindingsBoundsCatalogueOrRoutes"), TEXT("StageCount"), TEXT("StageEntry:"), TEXT("CueEntry:"),
			TEXT("MissingRoute:Truck2"), TEXT("InvalidRoute:Truck1"), TEXT("OutsideRoute:Truck1"),
			TEXT("ManagerCount"), TEXT("UnauthorizedStart:"), TEXT("GuestOwner:"), TEXT("ActiveOrUnlinked:"),
			TEXT("SovietOwner:"), TEXT("DuplicateOrUnboundSpawner:RT_AttackWaves"), TEXT("BindingCount"),
			TEXT("MissingOrDuplicateActor:Coop.Manager"), TEXT("DuplicateTag:Coop.Bindings"),
			TEXT("MissingTag:Coop.Bindings"), TEXT("TypeOrTransform:AirPatrol_South"),
			TEXT("LandingPoints:AirPatrol_South"), TEXT("MissingBinding:Coop.Start.1"),
			TEXT("ManifestMismatch:"), TEXT("MissingSourceRouteOrFactory:NoSuchSource")})
		{
			Expect(Test, Problems, Prefix);
		}
		if (not Problems.IsEmpty())
		{
			Test.TestEqual(TEXT("Startup preserves first error"), FCoopMapValidator::Inspect(World, Provider), Problems[0]);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinInvalidLevel, "RTS.Coop.BerlinMap.InvalidLevel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopBerlinInvalidLevel::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (not TestNotNull(TEXT("Transient fixture world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	FCoopEncounterProvider Provider;
	CoopBerlinFixtures::Expect(*this, FCoopMapValidator::InspectAll(*World, Provider), TEXT("MissingOrDuplicateBindings"));
	auto* Root = World->SpawnActor<ACoopBerlinBindings>();
	if (not TestNotNull(TEXT("Fixture bindings"), Root))
	{
		return false;
	}
	CoopBerlinFixtures::BrokenLevel(*this, *World, *Root);
	World->SpawnActor<ACoopBerlinBindings>();
	TestNull(TEXT("Multiple bindings rejected"), FCoopMapValidator::Bindings(*World));
	return not HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinInvalidFacts, "RTS.Coop.BerlinMap.InvalidFacts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCoopBerlinInvalidFacts::RunTest(const FString&)
{
	constexpr int32 PadCount = 4;
	TArray<FCoopMapFact> Facts;
	const auto Keys = FCoopMapValidator::Required();
	for (const FName Key : Keys)
	{
		auto& Fact = Facts.AddDefaulted_GetRef();
		Fact.Key = Key;
		Fact.Pads = PadCount;
	}
	if (Facts.IsEmpty() || not TestTrue(TEXT("Valid baseline"), FCoopMapValidator::Check(Facts).IsEmpty()))
	{
		return false;
	}
	const auto Duplicate = Facts.Last();
	Facts.Add(Duplicate);
	TestEqual(TEXT("Duplicate key"), FCoopMapValidator::Check(Facts), TEXT("DuplicateBinding:") + Duplicate.Key.ToString());
	Facts.Pop();
	Facts.Last().bTransform = false;
	TestEqual(TEXT("Invalid transform"), FCoopMapValidator::Check(Facts), TEXT("TypeOrTransform:") + Duplicate.Key.ToString());
	return not HasAnyErrors();
}
#endif
