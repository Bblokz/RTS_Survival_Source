#include "../../Map/CoopBerlinBindings.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "../../Enemy/Policy/CoopEnemyPolicy.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#include "NavigationData.h"
#include "NavMesh/RecastNavMesh.h"
#include "RTS_Survival/Game/Coop/Enemy/Claims/CoopVehicleRescue.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMuster.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/Skirmish/SkirmishSiteChecks.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "UObject/UnrealType.h"

namespace CoopBerlinTests
{
	static void LocalPoints(const AActor& Actor, const FName Name, TArray<FVector>& Positions)
	{
		const auto* Field = FindFProperty<FArrayProperty>(Actor.GetClass(), Name);
		const auto* Inner = Field ? CastField<FStructProperty>(Field->Inner) : nullptr;
		if (not Inner || Inner->Struct != TBaseStructure<FVector>::Get())
		{
			return;
		}
		const auto* Points = Field->ContainerPtrToValuePtr<TArray<FVector>>(&Actor);
		for (const FVector& Local : *Points)
		{
			Positions.AddUnique(Actor.GetActorTransform().TransformPosition(Local));
		}
	}

	static bool IsSquad(const FString& Type)
	{
		return Type.StartsWith(TEXT("Squad_"));
	}

	// Guard posts of soldiers may stand inside a ruin, where no vehicle has to pass.
	static void RecipeSpawns(const ACoopBerlinBindings& Root, const FCoopRecipe& Recipe, const bool bVehicles,
		TArray<FVector>& Positions)
	{
		if (Recipe.Group == ECoopGroup::Rail)
		{
			Positions.AddUnique(Recipe.Schedule.Unload);
			return;
		}
		if (Recipe.Group != ECoopGroup::Guard)
		{
			return;
		}
		TSet<FName> Posts;
		for (const auto& Slot : Recipe.Slots)
		{
			for (const auto& Pick : Slot.Options)
			{
				if (not bVehicles || not IsSquad(Pick.Type))
				{
					Posts.Add(FName(*(Pick.Post.IsEmpty() ? Recipe.Source : Pick.Post)));
				}
			}
		}
		for (const FName Post : Posts)
		{
			if (const auto* Actor = Root.Source(Post).Get())
			{
				Positions.AddUnique(Actor->GetActorLocation());
			}
		}
	}

	static TArray<FVector> Spawns(UWorld& World, const UCoopBerlinMap& Map, const ACoopBerlinBindings& Root,
		const bool bVehicles)
	{
		TArray<FVector> Positions;
		for (TActorIterator<AEnemyWaveSpawner> Wave(&World); Wave; ++Wave)
		{
			Positions.Append(FCoopEnemyPolicy::SpawnPoints(**Wave));
		}
		for (TActorIterator<AEnemyBattalionMuster> Actor(&World); Actor; ++Actor)
		{
			LocalPoints(**Actor, TEXT("SpawnPoints"), Positions);
		}
		for (TActorIterator<AEnemyAirDrop> Drop(&World); Drop; ++Drop)
		{
			LocalPoints(**Drop, TEXT("LandingPoints"), Positions);
		}
		for (const auto& Route : Map.Routes)
		{
			if (Route.Id.ToString().StartsWith(TEXT("Spawn.")))
			{
				Positions.Append(Route.Legs);
			}
		}
		for (const auto& Entry : Map.Encounters)
		{
			const auto* Asset = Entry.Get();
			if (not Asset)
			{
				continue;
			}
			for (const auto& Row : Asset->Content.Rows)
			{
				RecipeSpawns(Root, Row.Recipe, bVehicles, Positions);
			}
		}
		return Positions;
	}

	static bool Connected(const ANavigationData& Mesh, const FVector& From, const FVector& To)
	{
		UWorld* World = Mesh.GetWorld();
		if (not World || From.ContainsNaN() || To.ContainsNaN())
		{
			return false;
		}
		// Long Berlin routes can exhaust one search budget before reaching the target.
		bool bPartial = true;
		const auto Points = SkirmishSiteChecks::FindStagedPath(*World, &Mesh, From, To, bPartial);
		return not bPartial && not Points.IsEmpty();
	}

	static void Paths(FAutomationTestBase& Test, const ANavigationData& Mesh, const TArray<FVector>& Bases,
		const TArray<FVector>& Positions, const AActor* Crane)
	{
		// POI_ReichstagRuin in the Berlin inventory.
		const FVector Reichstag(8112, -15994.6, 0);
		for (const FVector& Base : Bases)
		{
			const FString Label = Mesh.GetConfig().Name.ToString() + TEXT(" HQ ") + Base.ToString();
			Test.TestTrue(Label + TEXT(" to Reichstag"), Connected(Mesh, Base, Reichstag));
			Test.TestTrue(Label + TEXT(" to crane"), Crane && Connected(Mesh, Base, Crane->GetActorLocation()));
			for (const FVector& Spawn : Positions)
			{
				Test.TestTrue(Label + TEXT(" from spawn ") + Spawn.ToString(), Connected(Mesh, Spawn, Base));
			}
		}
	}

	/** @brief Next to the harbour basin a tank can appear on its floor, from where no way leads out. */
	static void MusterSpawns(FAutomationTestBase& Test, UWorld& World, const ANavigationData& Mesh)
	{
		constexpr int32 Tanks = 4;
		constexpr double BasinZ = -300.;
		for (TActorIterator<AEnemyBattalionMuster> Muster(&World); Muster; ++Muster)
		{
			for (int32 Tank = 0; Tank < Tanks; ++Tank)
			{
				const FVector Spot = FCoopVehicleRescue::FindMusterSpawn(**Muster);
				const FString Label = TEXT("Battalion tank appears at ") + Spot.ToString();
				Test.AddInfo(Label);
				Test.TestTrue(Label + TEXT(" on the quay"), Spot.Z > BasinZ);
				// Reichstag, on the same bank as the muster.
				Test.TestTrue(Label + TEXT(" with a way out"), Connected(Mesh, Spot, FVector(8112, -15994.6, 0)));
			}
		}
	}

	void Navigation(FAutomationTestBase& Test, UWorld& World, const ACoopBerlinBindings& Root,
		const TArray<FVector>& Bases)
	{
		const auto* Map = Root.Definition.Get();
		if (not Map)
		{
			Test.AddError(TEXT("Missing navigation source definition"));
			return;
		}
		const auto Walkers = Spawns(World, *Map, Root, false);
		const auto Vehicles = Spawns(World, *Map, Root, true);
		Test.TestFalse(TEXT("Soviet spawn positions available"), Vehicles.IsEmpty());
		TSet<FName> Missing =
		{
			TEXT("Character"), TEXT("LightTank"), TEXT("MediumTank"), TEXT("HeavyTank")
		};
		for (TActorIterator<ARecastNavMesh> Mesh(&World); Mesh; ++Mesh)
		{
			const FName Agent = Mesh->GetConfig().Name;
			if (not Missing.Remove(Agent))
			{
				continue;
			}
			// The editor rebuilds the tiles after a map load; a path asked before that finds nothing.
			Mesh->EnsureBuildCompletion();
			if (not Mesh->GetRecastMesh() || Mesh->GetNavMeshTilesCount() == 0)
			{
				Test.AddWarning(TEXT("SKIPPED path queries, no loadable tiles for ") + Agent.ToString());
				continue;
			}
			if (Agent == TEXT("HeavyTank"))
			{
				MusterSpawns(Test, World, **Mesh);
			}
			Paths(Test, **Mesh, Bases, Agent == TEXT("Character") ? Walkers : Vehicles, Root.Source(TEXT("SupplyPoint_Crane")).Get());
		}
		for (const FName Agent : Missing)
		{
			Test.AddError(TEXT("Missing Recast nav data for ") + Agent.ToString());
		}
	}
}
#endif
