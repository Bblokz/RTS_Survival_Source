#include "CoopBerlinDataCommandlet.h"

#if WITH_EDITOR
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDropSettings.h"
#include "RTS_Survival/Enemy/AirPatrol/EnemyAirPatrolData.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieData.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMusterData.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Missions/Berlin/BerlinMissionForcesData.h"
#include "RTS_Survival/Missions/Berlin/Reichstag/BerlinReichstagWaveData.h"
#include "RTS_Survival/Missions/MissionClasses/SovietCounterattackMission/SovietCounterattackSettings.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "UObject/UnrealType.h"
#include "Engine/StaticMesh.h"
#include "Misc/Paths.h"
#include "RTS_Survival/Missions/MissionProps/SovietCargoTrain/SovietCargoTrain.h"

namespace CoopBake
{
	using EDifficulty = ERTSGameDifficulty;
	static int32 Milliseconds(const double Seconds)
	{
		constexpr double PerSecond = 1000.;
		return FMath::IsFinite(Seconds) && Seconds >= 0. && Seconds <= MAX_int32 / PerSecond
			? FMath::RoundToInt(Seconds * PerSecond) : INDEX_NONE;
	}

	static void Timing(FCoopRecipe& Recipe, const double First, const double Interval, const double Variance)
	{
		constexpr double PartsPerMillion = 1000000.;
		Recipe.Schedule.FirstMs = Milliseconds(First);
		Recipe.Schedule.IntervalMs = Milliseconds(Interval);
		Recipe.Schedule.VariancePPM = Variance >= 0. && Variance < 1.
			? FMath::RoundToInt(Variance * PartsPerMillion) : INDEX_NONE;
	}

	static FString Label(const EDifficulty Difficulty)
	{
		return StaticEnum<EDifficulty>()->GetNameStringByValue(static_cast<int64>(Difficulty));
	}

	static FCoopPick Pick(const FEnemyPlacementUnit& Unit)
	{
		FCoopPick Result;
		Result.Type = Unit.Kind == EEnemyPlacementUnitKind::Vehicle
			? StaticEnum<ETankSubtype>()->GetNameStringByValue(static_cast<int64>(Unit.VehicleSubtype))
			: StaticEnum<ESquadSubtype>()->GetNameStringByValue(static_cast<int64>(Unit.SquadSubtype));
		return Result;
	}

	static FCoopSlot& Slot(FCoopRecipe& Recipe, const int32 Count)
	{
		FCoopSlot& Result = Recipe.Slots.AddDefaulted_GetRef();
		Result.Count = Result.Maximum = Count;
		return Result;
	}

	static int32 Point(const FEnemyWaveSpawnerUnitEntry& Entry)
	{
		return Entry.SpawnPointIndex;
	}

	static int32 Point(const FEnemyAirDropUnitEntry&)
	{
		return INDEX_NONE;
	}

	template<typename TEntry>
	static void Append(FCoopRecipe& Recipe, const TArray<TEntry>& Entries,
		const EDifficulty From = EDifficulty::NewToRTS)
	{
		for (const TEntry& Entry : Entries)
		{
			FCoopSlot& Row = Slot(Recipe, Entry.Count);
			Row.From = From;
			for (const FEnemyPlacementUnit& Option : Entry.UnitOptions)
			{
				FCoopPick Unit = Pick(Option);
				Unit.SpawnIndex = Point(Entry);
				Row.Options.Add(Unit);
			}
		}
	}

	template<typename TUnits>
	static bool Cumulative(FCoopRecipe& Recipe, const AActor& Actor)
	{
		const FStructProperty* Property = FindFProperty<FStructProperty>(Actor.GetClass(), TEXT("Units"));
		if (not Property || Property->Struct != TUnits::StaticStruct())
		{
			return false;
		}
		const TUnits& Units = *Property->ContainerPtrToValuePtr<TUnits>(&Actor);
		Append(Recipe, Units.BaseUnits);
		Append(Recipe, Units.ExtraUnitsNormal, EDifficulty::Normal);
		Append(Recipe, Units.ExtraUnitsHard, EDifficulty::Hard);
		Append(Recipe, Units.ExtraUnitsBrutal, EDifficulty::Brutal);
		return true;
	}

	template<typename TPost>
	static void Posts(FCoopRecipe& Recipe, const TArray<TPost>& List)
	{
		const TArray<FCoopSlot> Reviewed = MoveTemp(Recipe.Slots);
		Recipe.Slots.Reset();
		for (const TPost& Post : List)
		{
			if (Post.UnitOptions.IsEmpty())
			{
				continue;
			}
			if constexpr (std::is_same_v<TPost, FEnemyStrongpointPost>)
			{
				if (Post.FromDifficulty > Recipe.Difficulty)
				{
					continue;
				}
			}
			const FString Key = Post.PostId.IsNone() ? FString::Printf(TEXT("Post_%d"), int32(&Post - List.GetData()))
				: Post.PostId.ToString();
			const FCoopSlot* Metadata = Reviewed.FindByPredicate([&Key](const FCoopSlot& Item)
			{
				return not Item.Options.IsEmpty() && Item.Options[0].Post == Key;
			});
			FCoopSlot& Row = Slot(Recipe, 1);
			for (const FEnemyPlacementUnit& Option : Post.UnitOptions)
			{
				FCoopPick Unit = Pick(Option);
				Unit.Post = Key;
				if (Metadata)
				{
					Unit.Adjacent = Metadata->Options[0].Adjacent;
				}
				Row.Options.Add(Unit);
			}
		}
	}

	static bool Drop(FCoopRecipe& Recipe, const AActor& Actor)
	{
		const auto* Points = FindFProperty<FArrayProperty>(Actor.GetClass(), TEXT("LandingPoints"));
		const auto* Field = FindFProperty<FObjectProperty>(Actor.GetClass(), TEXT("SettingsAsset"));
		const auto* Timer = FindFProperty<FStructProperty>(Actor.GetClass(), TEXT("Timing"));
		if (not Points || not Field || not Timer || Timer->Struct != FEnemyAirDropTiming::StaticStruct())
		{
			return false;
		}
		Recipe.Points = FScriptArrayHelper(Points, Points->ContainerPtrToValuePtr<void>(&Actor)).Num();
		const auto* Pace = Timer->ContainerPtrToValuePtr<FEnemyAirDropTiming>(&Actor);
		const auto* Override = Cast<UEnemyAirDropSettings>(Field->GetObjectPropertyValue_InContainer(&Actor));
		Timing(Recipe, Override ? Override->DelaySeconds : Pace->FirstDropDelay, Pace->DropInterval, 0.);
		if (not Override)
		{
			return Cumulative<FEnemyAirDropUnits>(Recipe, Actor);
		}
		if (not Override->GetOutermost()->GetName().StartsWith(FString(Solo) + TEXT("DataAssets/")))
		{
			return false;
		}
		FEnemyAirDropUnits Units;
		Override->BuildUnits(Units);
		Append(Recipe, Units.BaseUnits);
		Append(Recipe, Units.ExtraUnitsNormal, EDifficulty::Normal);
		Append(Recipe, Units.ExtraUnitsHard, EDifficulty::Hard);
		Append(Recipe, Units.ExtraUnitsBrutal, EDifficulty::Brutal);
		return true;
	}

	static bool Placed(FCoopRecipe& Recipe, const AActor& Actor)
	{
		if (Actor.IsA<AEnemyStrongpoint>())
		{
			const FArrayProperty* Property = FindFProperty<FArrayProperty>(Actor.GetClass(), TEXT("Posts"));
			if (not Property)
			{
				return false;
			}
			Posts(Recipe, *Property->ContainerPtrToValuePtr<TArray<FEnemyStrongpointPost>>(&Actor));
			return true;
		}
		Recipe.Slots.Reset();
		if (Actor.IsA<AEnemyWaveSpawner>())
		{
			const FArrayProperty* Points = FindFProperty<FArrayProperty>(Actor.GetClass(), TEXT("SpawnPoints"));
			if (not Points)
			{
				return false;
			}
			Recipe.Points = FScriptArrayHelper(Points, Points->ContainerPtrToValuePtr<void>(&Actor)).Num();
			const auto* Field = FindFProperty<FStructProperty>(Actor.GetClass(), TEXT("Timing"));
			if (not Field || Field->Struct != FEnemyWaveSpawnerTiming::StaticStruct())
			{
				return false;
			}
			const auto* Pace = Field->ContainerPtrToValuePtr<FEnemyWaveSpawnerTiming>(&Actor);
			Timing(Recipe, Pace->FirstWaveDelay, Pace->WaveInterval, Pace->IntervalVarianceFraction);
			return Cumulative<FEnemyWaveSpawnerUnits>(Recipe, Actor);
		}
		return Actor.IsA<AEnemyAirDrop>() && Drop(Recipe, Actor);
	}

	// The intro train and its cargo live in GerCampaign. Only accept real, same-name
	// copies under the co-op train folder. Redirectors back to solo are unsafe.
	static FString TrainPath(const FString& Original)
	{
		constexpr TCHAR Intro[] = TEXT("/Game/RTS_Survival/Blueprints/Missions/GerCampaign/IntroMission/");
		if (not Original.StartsWith(Intro))
		{
			return Original;
		}
		return FString(CoopData::Root) + TEXT("Train/") + FPaths::GetCleanFilename(Original);
	}

	static bool TrainAssets(FCoopSchedule& Schedule, const USovietCounterattackSettings& Data, FString& Error)
	{
		Schedule.TrainClass = TrainPath(Data.Train.TrainClass->GetPathName());
		const UClass* Train = Cast<UClass>(FSoftObjectPath(Schedule.TrainClass).TryLoad());
		if (not Train || Train->GetPathName() != Schedule.TrainClass ||
			not Train->IsChildOf(ASovietCargoTrain::StaticClass()) || Train->HasAnyClassFlags(CLASS_Abstract))
		{
			Error = TEXT("MissingCoopTrain:") + Schedule.TrainClass;
			return false;
		}
		Schedule.Cargo.Reset();
		for (const UStaticMesh* Mesh : Data.Train.CargoTankMeshes)
		{
			const FString Path = IsValid(Mesh) ? TrainPath(Mesh->GetPathName()) : FString();
			const UStaticMesh* Cargo = Path.IsEmpty() ? nullptr : Cast<UStaticMesh>(FSoftObjectPath(Path).TryLoad());
			if (not Cargo || Cargo->GetPathName() != Path)
			{
				Error = TEXT("MissingCoopCargo:") + Path;
				return false;
			}
			Schedule.Cargo.Add(Path);
		}
		return true;
	}

	static bool Rail(FCoopRecipe& Recipe, const USovietCounterattackSettings& Data, FString& Error)
	{
		Recipe.Group = ECoopGroup::Rail;
		const FSovietCounterattackDifficulty& Level = Data.GetDifficultySettings(Recipe.Difficulty);
		Recipe.Waves = Level.WaveCount;
		Timing(Recipe, Level.SecondsUntilSovietsArrive, Level.SecondsBetweenWaves, 0.);
		if (not Data.Spawns.bAllUnitsByTrain || not Data.Train.TrainClass || Data.Train.PathPoints.Num() < 2)
		{
			return false;
		}
		FCoopSchedule& Schedule = Recipe.Schedule;
		Schedule.Track = Data.Train.PathPoints;
		Schedule.Approach = Data.bTrainUsesOwnRoute ? Data.TrainAttackRoute : Data.AttackRoute;
		Schedule.Stop = Data.Train.StopFrontLocation;
		Schedule.Unload = Data.Spawns.StationSpawnLocation;
		Schedule.SpawnSpacing = Data.Spawns.SpawnSpacing;
		Schedule.UnloadMs = Milliseconds(Data.Train.UnloadDelaySeconds);
		Schedule.DepartMs = Milliseconds(Data.Train.DepartDelaySeconds);
		if (not TrainAssets(Schedule, Data, Error))
		{
			return false;
		}
		FCoopSlot& Pool = Slot(Recipe, Level.MinUnitsFirstWave);
		Pool.Maximum = Level.MaxUnitsFirstWave;
		Pool.Growth = Level.UnitsAddedPerWave;
		for (const ETankSubtype Tank : Level.TankTypes)
		{
			Pool.Options.Add(Pick(FEnemyPlacementUnit::MakeVehicle(Tank)));
		}
		for (const ESquadSubtype Squad : Level.SquadTypes)
		{
			Pool.Options.Add(Pick(FEnemyPlacementUnit::MakeSquad(Squad)));
		}
		const auto Boss = Data.GetLastWaveTankClass(Recipe.Difficulty, Recipe.Waves, Recipe.Waves);
		if (Boss.IsNull())
		{
			return Recipe.Boss.Type.IsEmpty();
		}
		Recipe.Boss.ClassPath = Boss.ToSoftObjectPath().ToString();
		const UClass* TankClass = Boss.LoadSynchronous();
		if (not TankClass || not TankClass->IsChildOf(ATankMaster::StaticClass()))
		{
			return false;
		}
		Recipe.Boss.bUnique = true;
		return not Recipe.Boss.Type.IsEmpty();
	}

	static bool Forces(FCoopRecipe& Recipe, const UBerlinMissionForcesData& Data, FString& Output)
	{
		const EDifficulty Source = Recipe.Difficulty == EDifficulty::Ironman ? EDifficulty::Brutal : Recipe.Difficulty;
		if (Data.GetName() != TEXT("DA_BerlinForces_") + Label(Source))
		{
			return false;
		}
		FEnemyFallbackSettings Watch = Data.Patrols.Fallback;
		Watch.OwningPlayerToWatch = 3;
		Recipe.Schedule.WatchOwner = Watch.OwningPlayerToWatch;
		Recipe.Schedule.Fallback.Reset();
		Recipe.Schedule.Reward.Reset();
		FEnemyFallbackSettings::StaticStruct()->ExportText(Recipe.Schedule.Fallback, &Watch, nullptr, nullptr, PPF_None, nullptr);
		FPlayerAirDropPayload::StaticStruct()->ExportText(Recipe.Schedule.Reward, &Data.ForgeStation.Reinforcements,
			nullptr, nullptr, PPF_None, nullptr);
		Output = TEXT("Forces_") + Label(Recipe.Difficulty);
		if (Recipe.Group == ECoopGroup::Guard)
		{
			Posts(Recipe, Data.ForgeStation.Garrison);
			return true;
		}
		Recipe.Slots.Reset();
		Append(Recipe, Data.Patrols.PatrolUnits);
		return Recipe.Group == ECoopGroup::Patrol;
	}

	static bool Native(FCoopRecipe& Recipe, const UObject& Asset, FString& Output, FString& Error)
	{
		const FString Name = Asset.GetName();
		if (const auto* Data = Cast<UBerlinMissionForcesData>(&Asset))
		{
			return Forces(Recipe, *Data, Output);
		}
		Recipe.Slots.Reset();
		if (const auto* Data = Cast<UBerlinReichstagWaveData>(&Asset))
		{
			Timing(Recipe, Data->FirstWaveDelaySeconds, Data->WaveIntervalSeconds, Data->IntervalVarianceFraction);
			Output = TEXT("ReichstagWaves");
			Recipe.Group = ECoopGroup::Attack;
			Append(Recipe, Data->GetWaveUnitsForDifficulty(Recipe.Difficulty));
			return Name == TEXT("DA_Berlin_ReichstagWaves") && Data->SpawnerId.ToString() == Recipe.Source;
		}
		if (const auto* Data = Cast<UEnemyAirPatrolData>(&Asset))
		{
			Timing(Recipe, Data->FirstPatrolDelaySeconds, Data->PatrolIntervalSeconds, Data->IntervalVarianceFraction);
			Output = TEXT("AirPatrols");
			Recipe.Group = ECoopGroup::Pad;
			Append(Recipe, Data->GetPatrolUnitsForDifficulty(Recipe.Difficulty));
			return Name == TEXT("DA_Berlin_AirPatrols");
		}
		if (const auto* Data = Cast<UEnemyBattalionMusterData>(&Asset))
		{
			Output = TEXT("Muster");
			Recipe.Group = ECoopGroup::Muster;
			const FEnemyBattalionMusterLevel& Level = Data->GetLevelForDifficulty(Recipe.Difficulty);
			Timing(Recipe, Data->FirstUnitDelaySeconds, Level.SecondsPerAddedUnit, 0.);
			Recipe.Schedule.WaitMs = Milliseconds(Data->MaxWaitForArrivalsSeconds);
			FCoopSlot& Pool = Slot(Recipe, Level.MaxUnits);
			for (const FEnemyPlacementUnit& Unit : Level.UnitOptions)
			{
				Pool.Options.Add(Pick(Unit));
			}
			return Name == TEXT("DA_Berlin_HeavyTankBattalion");
		}
		if (const auto* Data = Cast<UEnemyRunwaySortieData>(&Asset))
		{
			Output = TEXT("Sorties");
			Recipe.Group = ECoopGroup::Strike;
			const auto& Level = Data->GetLevelForDifficulty(Recipe.Difficulty);
			Timing(Recipe, Data->FirstSortieDelaySeconds, Level.SecondsBetweenSorties, Data->IntervalVarianceFraction);
			Recipe.Schedule.SpacingMs = Milliseconds(Data->TakeOffSpacingSeconds);
			Recipe.Schedule.DurationMs = Milliseconds(Level.SortieDurationSeconds);
			FCoopPick Plane;
			Plane.Type = TEXT("Aircraft_Sturmovic");
			Plane.ClassPath = Data->AircraftClassOverride.ToSoftObjectPath().ToString();
			Slot(Recipe, Data->GetLevelForDifficulty(Recipe.Difficulty).AircraftCount).Options.Add(Plane);
			return Name == TEXT("DA_Berlin_SturmovikSorties");
		}
		const auto* Data = Cast<USovietCounterattackSettings>(&Asset);
		Output = TEXT("Rail");
		return Data && Name == TEXT("DA_Berlin_ResponseForce") && Rail(Recipe, *Data, Error);
	}

	// Copy authored property text without creating a runtime reference to the source object.
	static void Settings(FCoopRecipe& Recipe, const UObject& Asset)
	{
		for (TFieldIterator<FProperty> It(Asset.GetClass()); It; ++It)
		{
			const FProperty* Field = *It;
			const FString Name = Field->GetName();
			if (not Field->HasAnyPropertyFlags(CPF_Edit) || Field->HasAnyPropertyFlags(CPF_Transient | CPF_EditorOnly)
				|| (StaticEnum<EDifficulty>()->GetValueByNameString(Name) != INDEX_NONE && Name != Label(Recipe.Difficulty)
				&& not (Recipe.Difficulty == EDifficulty::Ironman && Name == TEXT("Brutal"))))
			{
				continue;
			}
			FString Text;
			Field->ExportText_InContainer(0, Text, &Asset, nullptr, nullptr, PPF_None);
			if (Name == TEXT("Patrols"))
			{
				Text.ReplaceInline(TEXT("OwningPlayerToWatch=2"), TEXT("OwningPlayerToWatch=3"));
			}
			if (not Text.Contains(TEXT("/GerCampaign/")) && not Text.Contains(TEXT("/GerMissions/")))
			{
				Recipe.Settings += TEXT("\n") + Name + TEXT("=") + Text;
			}
		}
	}

	static bool HasGarrisonPosts(const TArray<FEnemyStrongpointPost>& PlacedPosts,
		const TArray<FEnemyStrongpointPostUnits>& Garrison)
	{
		TSet<FName> Available;
		for (const FEnemyStrongpointPost& Post : PlacedPosts)
		{
			if (Post.PostId.IsNone() || Available.Contains(Post.PostId))
			{
				return false;
			}
			Available.Add(Post.PostId);
		}
		for (const FEnemyStrongpointPostUnits& Assignment : Garrison)
		{
			if (Available.Remove(Assignment.PostId) == 0)
			{
				return false;
			}
		}
		return not Garrison.IsEmpty();
	}

	static bool PlacedForge(const FInputs& Inputs, const AEnemyStrongpoint& Station, FCoopRecipe& Recipe, FString& Output)
	{
		const EDifficulty Level = Recipe.Difficulty == EDifficulty::Ironman ? EDifficulty::Brutal : Recipe.Difficulty;
		const FString Package = FString(Solo) + TEXT("DataAssets/DA_BerlinForces_") + Label(Level);
		const auto* Data = Cast<UBerlinMissionForcesData>(Inputs.Assets.FindRef(Package).Get());
		const FArrayProperty* Property = FindFProperty<FArrayProperty>(Station.GetClass(), TEXT("Posts"));
		if (not Data || not Property || Recipe.Group != ECoopGroup::Guard || Recipe.Source != TEXT("ForgeStation"))
		{
			return false;
		}
		const auto& PlacedPosts = *Property->ContainerPtrToValuePtr<TArray<FEnemyStrongpointPost>>(&Station);
		if (not HasGarrisonPosts(PlacedPosts, Data->ForgeStation.Garrison) || not Forces(Recipe, *Data, Output))
		{
			return false;
		}
		Settings(Recipe, *Data);
		return true;
	}

	static bool ReadRow(FInputs& Inputs, const FCoopReviewEntry& Entry, FCoopRecipe& Recipe, FString& Output)
	{
		if (Entry.Disposition == TEXT("Native"))
		{
			const UObject* Asset = Inputs.Assets.FindRef(Entry.Origin).Get();
			if (not Asset || not Native(Recipe, *Asset, Output, Inputs.Error))
			{
				return false;
			}
			Settings(Recipe, *Asset);
			return true;
		}
		if (Entry.Disposition == TEXT("Placed"))
		{
			const AActor* Actor = Inputs.Placements.FindRef(Entry.Origin).Get();
			if (not Actor)
			{
				return false;
			}
			const auto* Station = Cast<AEnemyStrongpoint>(Actor);
			const bool bForge = Station && Station->GetStrongpointId() == TEXT("ForgeStation");
			if (not (bForge ? PlacedForge(Inputs, *Station, Recipe, Output) : Placed(Recipe, *Actor)))
			{
				return false;
			}
			Settings(Recipe, *Actor);
			return true;
		}
		return Entry.Disposition == TEXT("Literal") && not Inputs.Assets.Contains(Entry.Origin)
			&& not Recipe.Settings.IsEmpty();
	}

	static bool Preflight(FInputs& Inputs, const FCoopEncounterRow& Row)
	{
		const FCoopRecipe& Recipe = Row.Recipe;
		if (Row.bFixed)
		{
			return true;
		}
		constexpr int32 Seeds = 100;
		for (int32 Seed = 0; Seed < Seeds; ++Seed)
		{
			const int32 Wave = Seed == 0 ? Recipe.Waves : 1 + Seed % Recipe.Waves;
			const FCoopJob Job = CoopEncounter::Resolve(Recipe, {Seed, 0, Wave});
			if (not Job.Error.IsEmpty() || Job.Total < Job.Target || Job.Units.Num() < Job.Originals)
			{
				Inputs.Error = FString::Printf(TEXT("Infeasible:%s seed=%d wave=%d %s"), *Recipe.Source, Seed,
					Wave, *Job.Error);
				return false;
			}
		}
		return true;
	}

	static bool CheckClass(const FCoopPick& Pick, FString& Error)
	{
		if (Pick.ClassPath.IsEmpty())
		{
			return true;
		}
		const auto* Class = Cast<UClass>(FSoftObjectPath(Pick.ClassPath).TryLoad());
		if (not Class || Class->GetPathName() != Pick.ClassPath || Class->HasAnyClassFlags(CLASS_Abstract) ||
			not Class->IsChildOf(AActor::StaticClass()) ||
			(Pick.Type.StartsWith(TEXT("Tank_")) && not Class->IsChildOf(ATankMaster::StaticClass())))
		{
			Error = TEXT("InvalidSpawnClass:") + Pick.ClassPath;
			return false;
		}
		return true;
	}

	static bool CollectDependencies(FInputs& Inputs, FCoopEncounterRow& Row)
	{
		const FCoopRecipe& Recipe = Row.Recipe;
		if (not Recipe.Schedule.TrainClass.IsEmpty())
		{
			Inputs.Manifest.Dependencies.AddUnique(Recipe.Schedule.TrainClass);
			for (const FString& Path : Recipe.Schedule.Cargo)
			{
				Inputs.Manifest.Dependencies.AddUnique(Path);
			}
		}
		for (const FCoopPick& Escort : Recipe.Escorts)
		{
			if (not CheckClass(Escort, Inputs.Error))
			{
				return false;
			}
			if (not Escort.ClassPath.IsEmpty())
			{
				Inputs.Manifest.Dependencies.AddUnique(Escort.ClassPath);
			}
		}
		if (not Recipe.Boss.ClassPath.IsEmpty())
		{
			Inputs.Manifest.Dependencies.AddUnique(Recipe.Boss.ClassPath);
		}
		for (const FCoopSlot& SlotData : Recipe.Slots)
		{
			Row.bFixed &= SlotData.Options.Num() == 1 && SlotData.Maximum == SlotData.Count && SlotData.Growth == 0;
			for (const FCoopPick& Option : SlotData.Options)
			{
				if (not CheckClass(Option, Inputs.Error))
				{
					return false;
				}
				if (not Option.ClassPath.IsEmpty())
				{
					Inputs.Manifest.Dependencies.AddUnique(Option.ClassPath);
				}
			}
		}
		return CheckClass(Recipe.Boss, Inputs.Error);
	}

	static bool BakeRow(FInputs& Inputs, const FCoopReviewEntry& Entry, FCoopRecipe Recipe)
	{
		FString Output = TEXT("Spawns");
		if (not ReadRow(Inputs, Entry, Recipe, Output) || Recipe.Settings.Contains(TEXT("/GerCampaign/")) ||
			Recipe.Settings.Contains(TEXT("/GerMissions/")) ||
			not CoopEncounter::Validate(Recipe, Inputs.Error))
		{
			Inputs.Error += TEXT(" InvalidInput:") + Entry.Origin + TEXT("/") + Recipe.Source;
			return false;
		}
		if ((Output == TEXT("Muster") || Output == TEXT("ReichstagWaves")) &&
			Recipe.Factory != TEXT("RT_Base_Rus_Building_Factory_1"))
		{
			Inputs.Error = TEXT("MissingFactory:") + Recipe.Source;
			return false;
		}
		FCoopBundle& Bundle = Inputs.Bundles.FindOrAdd(Output);
		Bundle.Name = Output;
		FCoopEncounterRow& Row = Bundle.Rows.AddDefaulted_GetRef();
		Row.Recipe = Recipe;
		Row.bFixed = Recipe.Group != ECoopGroup::Rail && Recipe.Group != ECoopGroup::Muster;
		if (not CollectDependencies(Inputs, Row))
		{
			return false;
		}
		for (int32 Wave = 1; Wave <= Recipe.Waves; ++Wave)
		{
			if (Wave > 1)
			{
				Row.EarlierWaves.Add(MoveTemp(Row.Golden));
			}
			Row.Golden = CoopEncounter::Resolve(Recipe, {CoopEncounter::GoldenSeed, 0, Wave});
			if (not Row.Golden.Error.IsEmpty())
			{
				Inputs.Error = Row.Golden.Error + TEXT(":") + Recipe.Source;
				return false;
			}
		}
		return Preflight(Inputs, Row);
	}

	static bool CheckCoverage(FInputs& Inputs)
	{
		TArray<FCoopRecipe> Recipes;
		for (auto& Pair : Inputs.Bundles)
		{
			Pair.Value.Rows.StableSort([](const FCoopEncounterRow& Left, const FCoopEncounterRow& Right)
			{
				return Left.Recipe.Source == Right.Recipe.Source ? Left.Recipe.Difficulty < Right.Recipe.Difficulty
					: Left.Recipe.Source < Right.Recipe.Source;
			});
			for (const FCoopEncounterRow& Row : Pair.Value.Rows)
			{
				Recipes.Add(Row.Recipe);
			}
		}
		FCoopEncounterProvider Provider;
		if (not Provider.InstallFixture(Recipes, Inputs.Error))
		{
			return false;
		}
		for (const TCHAR* Required : {TEXT("ReichstagWaves"), TEXT("Muster"), TEXT("Sorties"), TEXT("Rail"),
			TEXT("AirPatrols"), TEXT("Forces_NewToRTS"), TEXT("Forces_Normal"), TEXT("Forces_Hard"),
			TEXT("Forces_Brutal"), TEXT("Forces_Ironman"), TEXT("Spawns")})
		{
			if (not Inputs.Bundles.Contains(Required))
			{
				Inputs.Error = FString(TEXT("MissingOutput:")) + Required;
				return false;
			}
		}
		for (const TCHAR* Source : {TEXT("BerlinPatrol_Central"), TEXT("BerlinPatrol_North"), TEXT("BerlinPatrol_South"),
			TEXT("RT_AttackWaves"), TEXT("AirPatrol_South"), TEXT("BLV_SturmovikSorties"),
			TEXT("RT_HeavyTankBattalion"), TEXT("RY_Rail_Main"), TEXT("ForgeStation")})
		{
			const int32 Count = Recipes.FilterByPredicate([Source](const FCoopRecipe& Recipe)
			{
				return Recipe.Source == Source;
			}).Num();
			if (Count != static_cast<int32>(EDifficulty::Ironman) + 1)
			{
				Inputs.Error = FString(TEXT("MissingDifficulty:")) + Source;
				return false;
			}
		}
		return true;
	}

	bool Convert(FInputs& Inputs)
	{
		for (const TCHAR* Excluded : {TEXT("DA_Berlin_ReichstagTraining"), TEXT("DA_Berlin_ArrivalForce")})
		{
			const FString Package = FString(Solo) + TEXT("DataAssets/") + Excluded;
			if (not Inputs.Assets.Contains(Package) || not Inputs.Manifest.Exclusions.ContainsByPredicate([&Package](const FString& Item)
			{
				return Item.StartsWith(Package + TEXT("="));
			}))
			{
				Inputs.Error = TEXT("RequiredExclusion:") + Package;
				return false;
			}
		}
		Inputs.Manifest.Exclusions.Add(TEXT("ForgeStation.Reinforcements=human unchanged"));
		Inputs.Review.Entries.StableSort([](const FCoopReviewEntry& Left, const FCoopReviewEntry& Right)
		{
			return Left.Origin == Right.Origin ? Left.NodeId < Right.NodeId : Left.Origin < Right.Origin;
		});
		for (const FCoopReviewEntry& Entry : Inputs.Review.Entries)
		{
			if (Entry.Disposition == TEXT("Exclude") && Entry.Rows.IsEmpty())
			{
				continue;
			}
			if (Entry.Rows.IsEmpty())
			{
				Inputs.Error = TEXT("MissingRows:") + Entry.Origin;
				return false;
			}
			for (const FCoopRecipe& Recipe : Entry.Rows)
			{
				if (not BakeRow(Inputs, Entry, Recipe))
				{
					return false;
				}
			}
		}
		for (const FString& Path : Inputs.Manifest.Dependencies)
		{
			if ((not Path.StartsWith(TEXT("/Game/")) && not Path.StartsWith(TEXT("/Script/"))) || Path.Contains(TEXT("/GerCampaign/")) ||
				Path.Contains(TEXT("/GerMissions/")) || not FSoftObjectPath(Path).TryLoad())
			{
				Inputs.Error = TEXT("MissingOrForeignDependency:") + Path;
				return false;
			}
		}
		Inputs.Manifest.Dependencies.Sort();
		Inputs.Manifest.Exclusions.Sort();
		FCoopBundle& Values = Inputs.Bundles.FindOrAdd(TEXT("Values"));
		Values.Name = TEXT("Values");
		Values.Values = CoopEncounter::Prices();
		return CheckCoverage(Inputs);
	}

#if WITH_DEV_AUTOMATION_TESTS
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCoopBerlinReviewTest, "RTS.Coop.Data.BerlinReview",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FCoopBerlinReviewTest::RunTest(const FString&)
	{
		const FString Intro = TEXT("/Game/RTS_Survival/Blueprints/Missions/GerCampaign/IntroMission/");
		const FString Destination = FString(CoopData::Root) + TEXT("Train/");
		const FString Blueprint = TEXT("BP_SovietCargoTrain.BP_SovietCargoTrain_C");
		const FString Cargo = TEXT("SM_CargoTank_IS2.SM_CargoTank_IS2");
		TestEqual(TEXT("generated class"), TrainPath(Intro + Blueprint), Destination + Blueprint);
		TestEqual(TEXT("nested mesh"), TrainPath(Intro + TEXT("CargoTrain/") + Cargo), Destination + Cargo);
		TestEqual(TEXT("already copied"), TrainPath(Destination + Cargo), Destination + Cargo);

		TArray<FEnemyStrongpointPost> Locations;
		Locations.AddDefaulted_GetRef().PostId = TEXT("Arch");
		Locations.AddDefaulted_GetRef().PostId = TEXT("Console");
		TArray<FEnemyStrongpointPostUnits> Assignments;
		Assignments.AddDefaulted_GetRef().PostId = TEXT("Arch");
		TestTrue(TEXT("unused post allowed"), HasGarrisonPosts(Locations, Assignments));
		Assignments.AddDefaulted_GetRef().PostId = TEXT("Arch");
		TestFalse(TEXT("duplicate assignment"), HasGarrisonPosts(Locations, Assignments));
		Assignments.Last().PostId = TEXT("CrewHut");
		TestFalse(TEXT("no transform"), HasGarrisonPosts(Locations, Assignments));
		return true;
	}
#endif
}
#endif
