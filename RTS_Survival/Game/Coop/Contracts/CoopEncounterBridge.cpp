#include "CoopMatchContext.h"
#include "../../Net/Lobby/RTSCoopMatchSetup.h"
#include "RTS_Survival/Enemy/AirPatrol/EnemyAirPatrolBase.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieBase.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMuster.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "Engine/StaticMesh.h"
#include "../Enemy/Scripts/CoopRecipeValidation.h"
#include "Components/BoxComponent.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackMission.h"

namespace CoopBridge
{
	using Type = EAllUnitType;

	const UEnum* Enum(const Type Kind)
	{
		switch (Kind)
		{
		case Type::UNType_Squad:
			return StaticEnum<ESquadSubtype>();
		case Type::UNType_Tank:
			return StaticEnum<ETankSubtype>();
		case Type::UNType_Aircraft:
			return StaticEnum<EAircraftSubtype>();
		default:
			return nullptr;
		}
	}

	FString Name(const FTrainingOption& Option)
	{
		const auto* Values = Enum(Option.UnitType);
		return Values ? Values->GetNameStringByValue(Option.SubtypeValue) : FString();
	}

	FTrainingOption Option(const FString& Name)
	{
		const auto Kind = Name.StartsWith(TEXT("Squad_")) ? Type::UNType_Squad :
			Name.StartsWith(TEXT("Aircraft_")) ? Type::UNType_Aircraft : Type::UNType_Tank;
		const int64 Value = Enum(Kind)->GetValueByNameString(Name);
		return Value >= 0 && Value <= MAX_uint8 ? FTrainingOption(Kind, uint8(Value)) : FTrainingOption();
	}

	ECoopSource Kind(const ECoopGroup Group)
	{
		switch (Group)
		{
		case ECoopGroup::Guard:
			return ECoopSource::Post;
		case ECoopGroup::Patrol:
			return ECoopSource::Ground;
		case ECoopGroup::Pad:
			return ECoopSource::Air;
		case ECoopGroup::Attack:
			return ECoopSource::Repeat;
		case ECoopGroup::Muster:
			return ECoopSource::Muster;
		case ECoopGroup::Rail:
			return ECoopSource::Rail;
		default:
			return ECoopSource::Sortie;
		}
	}

	FCoopJob Resolve(FCoopEncounterProvider& Data, const FCoopRecipe& Recipe, const FCoopRoll Roll,
		const TArray<FTrainingOption>& Prefix)
	{
		if (Recipe.Group != ECoopGroup::Muster)
		{
			return Data.Resolve(Recipe.Source, Recipe.Difficulty, Roll.Seed, Roll.Occurrence, Roll.Wave);
		}
		const auto Gather = Data.Gather(Recipe.Source, Recipe.Difficulty, Roll);
		TArray<FCoopPick> Living;
		for (const auto& Unit : Gather.Units)
		{
			if (Prefix.IsValidIndex(Living.Num()) && Name(Prefix[Living.Num()]) == Unit.Pick.Type)
			{
				Living.Add(Unit.Pick);
			}
		}
		return Living.Num() == Prefix.Num()
			? Data.ReleaseMuster(Recipe.Source, Recipe.Difficulty, Roll, Living) : FCoopJob();
	}

	/** One slot per unit beside the train. On one shared spot the tanks blocked each other at the ramp for minutes. */
	TArray<FVector> UnloadSlots(const ACoopBerlinBindings& Root, const FCoopRecipe& Recipe, const FCoopJob& Job)
	{
		const auto& Schedule = Recipe.Schedule;
		TArray<bool> Infantry;
		for (const auto& Member : Job.Units)
		{
			Infantry.Add(Option(Member.Pick.Type).UnitType == Type::UNType_Squad);
		}
		const FVector Heading = Schedule.Approach.IsEmpty() ? FVector::ForwardVector
			: (Schedule.Approach[0] - Schedule.Unload).GetSafeNormal2D();
		// Only the direction matters. A point this far away skips the grid's long path test to it for every unit.
		constexpr float BeyondPathTest = 1000000.f;
		constexpr float SlotSpacing = 800.f;
		return GetDefault<USovietCounterattackMission>()->BuildSpawnGridAt(Root.GetWorld(), Schedule.Unload,
			Job.Units.Num(), Schedule.Unload + Heading * BeyondPathTest, Infantry, SlotSpacing);
	}

	FCoopDispatch Dispatch(const ACoopBerlinBindings& Root, const FCoopRecipe& Recipe,
		const FCoopJob& Job, const int32 Launch, const bool bPreview = false)
	{
		FCoopDispatch Out;
		if (not Job.Error.IsEmpty())
		{
			return Out;
		}
		Out.Capacity = {Recipe.Capacity, Recipe.PerSeat};
		auto* Source = Root.Source(*Recipe.Source).Get();
		const auto* Spawner = Cast<AEnemyWaveSpawner>(Source);
		const auto Points = Spawner ? FCoopEnemyPolicy::SpawnPoints(*Spawner) :
			Root.Route(*FString(TEXT("Spawn.") + Recipe.Source));
		TArray<int32> Uses;
		Uses.Init(0, Points.Num());
		int32 SpreadIndex = 0;
		const auto Unload = Recipe.Group == ECoopGroup::Rail && not bPreview
			? UnloadSlots(Root, Recipe, Job) : TArray<FVector>();
		for (const auto& Member : Job.Units)
		{
			const int32 Slot = Out.Units.Num();
			auto& Unit = Out.Units.AddDefaulted_GetRef();
			Unit.Type = Option(Member.Pick.Type);
			Unit.CV = Member.Value;
			Unit.bBoss = Member.bBoss;
			Unit.Sector = uint8(CoopEncounter::Seat(Member.Share, Launch));
			const int32 Index = not Points.IsEmpty() && Member.Pick.SpawnIndex == INDEX_NONE
				? SpreadIndex++ % Points.Num() : Member.Pick.SpawnIndex;
			auto* Post = Member.Pick.Post.IsEmpty() ? Source : Root.Source(*Member.Pick.Post).Get();
			Unit.Spawn = Unload.IsValidIndex(Slot) ? Unload[Slot]
				: Recipe.Group == ECoopGroup::Rail ? Recipe.Schedule.Unload :
				Points.IsValidIndex(Index) ? Points[Index] : Post ? Post->GetActorLocation() : FVector::ZeroVector;
			if (not bPreview && Spawner && Points.IsValidIndex(Index))
			{
				Unit.Spawn = FCoopEnemyPolicy::Spread(*Spawner, Points[Index], Uses[Index]++);
			}
			if (not Member.Pick.ClassPath.IsEmpty())
			{
				Unit.OverrideClass = Cast<UClass>(FSoftObjectPath(Member.Pick.ClassPath).ResolveObject());
			}
			if (Recipe.Schedule.Cargo.IsValidIndex(Member.Car))
			{
				Unit.Flatcar = Cast<UStaticMesh>(FSoftObjectPath(Recipe.Schedule.Cargo[Member.Car]).ResolveObject());
			}
		}
		return Out;
	}

	void AddSource(ACoopBerlinBindings& Root, FCoopEnemyBindings& Map, const FCoopRecipe& Recipe)
	{
		auto& Spec = Map.Sources.AddDefaulted_GetRef();
		Spec.Id = FName(*Recipe.Source);
		Spec.Kind = Kind(Recipe.Group);
		Spec.Delay = Recipe.Schedule.FirstMs;
		Spec.Interval = Recipe.Schedule.IntervalMs;
		constexpr float PartsPerMillion = 1000000.f;
		Spec.Variance = Recipe.Schedule.VariancePPM / PartsPerMillion;
		Spec.Ground = Cast<AEnemyWaveSpawner>(Root.Source(Spec.Id).Get());
		Spec.Factory = Root.Source(*Recipe.Factory);
		Spec.bEscort = not Recipe.Escorts.IsEmpty();
		Spec.bAddsSupply = true;
		FCoopEnemyPolicy::ReadMovement(Spec);
		if (Spec.Kind == ECoopSource::Muster && not Recipe.Slots.IsEmpty())
		{
			Spec.Gather = Recipe.Slots[0].Count;
			Spec.TankGap = Spec.Interval;
		}
		if (Spec.Kind == ECoopSource::Repeat || Spec.Kind == ECoopSource::Air
			|| Spec.Kind == ECoopSource::Sortie || Spec.Kind == ECoopSource::Muster)
		{
			Spec.Count = 0;
		}
		if (Spec.Kind == ECoopSource::Rail)
		{
			const auto& Schedule = Recipe.Schedule;
			Map.Rail.TrainClass = Cast<UClass>(FSoftObjectPath(Schedule.TrainClass).ResolveObject());
			Map.Rail.Path = Schedule.Track;
			Map.Rail.Stop = Schedule.Stop;
			Map.Rail.Unload = Schedule.UnloadMs;
			Map.Rail.Depart = Schedule.DepartMs;
		}
	}
}

bool FCoopMatchContext::ConfigureSources(ACoopBerlinBindings& Root, const FRTSCoopMatchSetup& Setup, FCoopEnemyBindings& Map)
{
	Patrol[0] = TEXT("BerlinPatrol_Central");
	Patrol[1] = TEXT("BerlinPatrol_North");
	Patrol[2] = TEXT("BerlinPatrol_South");
	Map.Pads = Cast<AEnemyAirPatrolBase>(Root.Source(TEXT("AirPatrol_South")).Get());
	Map.Runway = Cast<AEnemyRunwaySortieBase>(Root.Source(TEXT("BLV_SturmovikSorties")).Get());
	Map.Muster = Cast<AEnemyBattalionMuster>(Root.Source(TEXT("RT_HeavyTankBattalion")).Get());
	const auto Catalogue = Berlin->Provider.Recipes();
	for (const auto& Recipe : Catalogue)
	{
		if (Recipe.Difficulty != Setup.Shared.Difficulty)
		{
			continue;
		}
		const FName Id(*Recipe.Source);
		Recipes.Add(Id, Recipe);
		CoopBridge::AddSource(Root, Map, Recipe);
		if (Recipe.Group == ECoopGroup::Rail)
		{
			RailSource = Id;
		}
	}
	const TWeakObjectPtr<ACoopBerlinBindings> Weak(&Root);
	Map.Value = [this](const FTrainingOption& Option)
	{
		return Berlin->Provider.Value(CoopBridge::Name(Option));
	};
	Map.RollTank = [this](FName Id, uint32 Seed, int32 Wave, int32 Index)
	{
		const auto* Recipe = Recipes.Find(Id);
		if (not Recipe)
		{
			return FTrainingOption();
		}
		const auto Job = Berlin->Provider.Gather(Recipe->Source, Recipe->Difficulty, {int32(Seed), 1, Wave});
		// The index counts on over later battalions and tanks lost on the way, so it runs past one battalion's list.
		return Job.Units.IsEmpty() ? FTrainingOption()
			: CoopBridge::Option(Job.Units[Index % Job.Units.Num()].Pick.Type);
	};
	Map.Resolve = [this, Weak](FName Id, ERTSGameDifficulty Difficulty, uint32 Seed, uint32 Occurrence,
		int32 Wave, const TArray<FTrainingOption>& Prefix)
	{
		const auto* Recipe = Recipes.Find(Id);
		if (not Recipe || not Weak.Get() || Recipe->Difficulty != Difficulty)
		{
			return FCoopDispatch();
		}
		// Trains sent after the last wave repeat that wave.
		const int32 Number = Recipe->Group == ECoopGroup::Rail ? FMath::Min(int32(Occurrence), Recipe->Waves) : Wave;
		const auto Job = CoopBridge::Resolve(Berlin->Provider, *Recipe, {int32(Seed), int32(Occurrence), Number}, Prefix);
		return CoopBridge::Dispatch(*Weak.Get(), *Recipe, Job, Number - 1);
	};
	return Map.Pads.Get() && Map.Runway.Get() && Map.Muster.Get() && Map.Rail.TrainClass.Get();
}

bool FCoopMatchContext::CheckSources(ACoopBerlinBindings& Root, FCoopBerlinGate& Gate)
{
	const auto* Map = Root.Definition.Get();
	const auto* Home = Root.Home().Get();
	if (not Map || not Home || Home->GetComponentsByTag(UBoxComponent::StaticClass(), TEXT("Volume")).Num() != 1
		|| Home->GetComponentsByTag(USceneComponent::StaticClass(), TEXT("HQ")).Num() != 1)
	{
		Gate.Error = TEXT("SovietHome");
		return false;
	}
	const auto Catalogue = Gate.Provider.Recipes();
	for (const auto& Recipe : Catalogue)
	{
		const auto* Area = Map->AlarmAreas.Find(Recipe.Difficulty);
		if (not Area || Area->Centre.ContainsNaN() || not FMath::IsFinite(Area->North)
			|| not FMath::IsFinite(Area->Radius) || Area->Radius <= 0
			|| Area->Aircraft.ContainsByPredicate([](const auto& Type) { return not Type.Get(); })
			|| not Map->RoofGuns.Contains(Recipe.Difficulty) || not Root.Source(*Recipe.Source).Get())
		{
			Gate.Error = TEXT("SourceSettings:") + Recipe.Source;
			return false;
		}
		const FCoopEnemyLimits Limits{Recipe.Difficulty, ESkirmishPersonality::Balanced};
		for (int32 Wave = 1; Wave <= Recipe.Waves; ++Wave)
		{
			const auto Job = CoopEncounter::Resolve(Recipe, {CoopEncounter::GoldenSeed, 1, Wave});
			const auto Preview = CoopBridge::Dispatch(Root, Recipe, Job, Wave - 1, true);
			const auto Fault = CoopEnemy::Validate(CoopBridge::Kind(Recipe.Group), Preview, Limits.Pressure(0));
			if (not Fault.IsNone())
			{
				Gate.Error = Fault.ToString() + TEXT(":") + Recipe.Source;
				return false;
			}
		}
	}
	return not Catalogue.IsEmpty();
}
