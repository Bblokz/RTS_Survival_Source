#include "CoopBerlinBindings.h"

#include "Components/SceneComponent.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/World.h"
#include "RTS_Survival/Enemy/AirDrop/EnemyAirDrop.h"
#include "RTS_Survival/Enemy/AirPatrol/EnemyAirPatrolBase.h"
#include "RTS_Survival/Enemy/AirSortie/EnemyRunwaySortieBase.h"
#include "RTS_Survival/Enemy/BattalionMuster/EnemyBattalionMuster.h"
#include "RTS_Survival/Enemy/EnemyController/EnemyController.h"
#include "RTS_Survival/Enemy/EnemyWaves/WaveSpawner/EnemyWaveSpawner.h"
#include "RTS_Survival/Missions/MissionManager/MissionManager.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "UObject/UnrealType.h"

ACoopBerlinBindings::ACoopBerlinBindings()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PrimaryActorTick.bCanEverTick = false;
}

TWeakObjectPtr<AActor> ACoopBerlinBindings::Source(const FName Key) const
{
	for (const FCoopMapLink& Link : Links)
	{
		if (Link.Key == Key)
		{
			return Link.Target;
		}
	}
	return nullptr;
}

TWeakObjectPtr<AActor> ACoopBerlinBindings::Start(const int32 Id) const
{
	return Source(*FString::Printf(TEXT("Coop.Start.%d"), Id));
}

TWeakObjectPtr<AActor> ACoopBerlinBindings::Home() const
{
	return Source(TEXT("Coop.SovietHome"));
}

TArray<FVector> ACoopBerlinBindings::Route(const FName Id) const
{
	const UCoopBerlinMap* Map = Definition.Get();
	if (not Map)
	{
		return {};
	}
	for (const FCoopRoute& Path : Map->Routes)
	{
		if (Path.Id == Id)
		{
			return Path.Legs;
		}
	}
	return {};
}

TArray<FName> FCoopMapValidator::Required()
{
	return {
		TEXT("Coop.Bindings"), TEXT("Coop.Manager"), TEXT("Coop.Start.1"), TEXT("Coop.Start.2"),
		TEXT("Coop.Field.1"), TEXT("Coop.Field.2"), TEXT("Coop.SovietHome"), TEXT("BerlinPatrol_Central"),
		TEXT("BerlinPatrol_North"), TEXT("BerlinPatrol_South"), TEXT("AirPatrol_South"), TEXT("RT_AttackWaves"),
		TEXT("RT_Base_Rus_Building_Factory_1"), TEXT("RT_HeavyTankBattalion"), TEXT("BLV_SturmovikSorties"),
		TEXT("BerlinReichstagAlarm"), TEXT("Coop.Forecourt"), TEXT("ForgeStation"), TEXT("BerlinFieldHospital"),
		TEXT("BerlinRelayRoofGun"), TEXT("BP_Berlin_RelayFlag"), TEXT("RY_Rail_Main"), TEXT("RY_Target_Ramp"),
		TEXT("RY_Target_SwitchTower"), TEXT("SupplyPoint_Crane"), TEXT("Coop.POI.CellarPeople"),
		TEXT("Coop.POI.DemeterPod"), TEXT("Coop.POI.Ju52Crash")
	};
}

FString FCoopMapValidator::Check(const TArray<FCoopMapFact>& Facts)
{
	TSet<FName> Seen;
	constexpr int32 Soviet = 3;
	constexpr int32 Pads = 4;
	for (const FCoopMapFact& Fact : Facts)
	{
		const FString Key = Fact.Key.ToString();
		if (Fact.Key.IsNone() || Seen.Contains(Fact.Key))
		{
			return TEXT("DuplicateBinding:") + Key;
		}
		Seen.Add(Fact.Key);
		if (not Fact.bTag)
		{
			return TEXT("MissingTag:") + Key;
		}
		if (Fact.bSoviet && Fact.Owner != Soviet)
		{
			return TEXT("SovietOwner:") + Key;
		}
		if (not Fact.bType || not Fact.bTransform)
		{
			return TEXT("TypeOrTransform:") + Key;
		}
		if (Fact.Key == TEXT("AirPatrol_South") && Fact.Pads != Pads)
		{
			return TEXT("LandingPoints:") + Key;
		}
	}
	const TArray<FName> Keys = Required();
	for (const FName Key : Keys)
	{
		if (not Seen.Contains(Key))
		{
			return TEXT("MissingBinding:") + Key.ToString();
		}
	}
	return {};
}

namespace CoopLevel
{
	static TArray<AActor*> Actors(UWorld& World)
	{
		TArray<AActor*> Result;
		TArray<ULevel*> Levels = World.GetLevels();
		Levels.AddUnique(World.PersistentLevel);
		if (IsRunningCommandlet())
		{
			for (const ULevelStreaming* Stream : World.GetStreamingLevels())
			{
				UPackage* Package = Stream ? FindPackage(nullptr, *Stream->GetWorldAssetPackageName()) : nullptr;
				UWorld* Sub = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
				Levels.AddUnique(Sub ? Sub->PersistentLevel.Get() : nullptr);
			}
		}
		for (ULevel* Level : Levels)
		{
			if (not IsValid(Level))
			{
				continue;
			}
			for (AActor* Actor : Level->Actors)
			{
				if (IsValid(Actor) && not Actor->IsEditorOnly())
				{
					Result.Add(Actor);
				}
			}
		}
		return Result;
	}

	static FName PlacementId(const AActor& Actor)
	{
		for (const TCHAR* Name : {TEXT("SpawnerId"), TEXT("AirPatrolId"), TEXT("MusterId"), TEXT("SortieId")})
		{
			const auto* Field = FindFProperty<FNameProperty>(Actor.GetClass(), Name);
			if (Field)
			{
				return Field->GetPropertyValue_InContainer(&Actor);
			}
		}
		return NAME_None;
	}

	static int32 CountPoints(const AActor& Actor, const TCHAR* Name)
	{
		const FArrayProperty* Field = FindFProperty<FArrayProperty>(Actor.GetClass(), Name);
		return Field ? FScriptArrayHelper(Field, Field->ContainerPtrToValuePtr<void>(&Actor)).Num() : 0;
	}

	static bool ReadyPlacement(const AActor& Actor, const AActor* Factory)
	{
		const auto* Auto = FindFProperty<FBoolProperty>(Actor.GetClass(), TEXT("bStartOnBeginPlay"));
		if (Auto && Auto->GetPropertyValue_InContainer(&Actor))
		{
			return false;
		}
		if (Actor.IsA<AEnemyAirDrop>())
		{
			const auto* Field = FindFProperty<FStructProperty>(Actor.GetClass(), TEXT("Timing"));
			return Field && Field->Struct == FEnemyAirDropTiming::StaticStruct() &&
				not Field->ContainerPtrToValuePtr<FEnemyAirDropTiming>(&Actor)->bStartOnBeginPlay &&
				CountPoints(Actor, TEXT("LandingPoints")) > 0;
		}
		if (const auto* Wave = Cast<AEnemyWaveSpawner>(&Actor))
		{
			if (Wave->GetStartsOnBeginPlay() || Wave->GetSpawnerId().IsNone())
			{
				return false;
			}
			const auto* Field = FindFProperty<FStructProperty>(Actor.GetClass(), TEXT("Ownership"));
			const auto* Ownership = Field ? Field->ContainerPtrToValuePtr<FEnemyWaveSpawnerOwnership>(&Actor) : nullptr;
			return Wave->GetSpawnerId() != TEXT("RT_AttackWaves") ||
				(Factory && Ownership && Ownership->OwningBuilding.Get() == Factory);
		}
		if (Actor.IsA<AEnemyBattalionMuster>())
		{
			const auto* Field = FindFProperty<FObjectProperty>(Actor.GetClass(), TEXT("MusterOnlyWhileAlive"));
			return Factory && Field && Field->GetObjectPropertyValue_InContainer(&Actor) == Factory &&
				CountPoints(Actor, TEXT("SpawnPoints")) > 0;
		}
		if (Actor.IsA<AEnemyRunwaySortieBase>())
		{
			return CountPoints(Actor, TEXT("ClimbOutPoints")) > 0 && CountPoints(Actor, TEXT("ExitPoints")) > 0;
		}
		return not Actor.IsA<AEnemyAirPatrolBase>() || CountPoints(Actor, TEXT("PatrolPoints")) >= 2;
	}

	static bool HasClass(const AActor& Actor, const FName Key)
	{
		if (Key.ToString().StartsWith(TEXT("BerlinPatrol_")) || Key == TEXT("RT_AttackWaves"))
		{
			return Actor.IsA<AEnemyWaveSpawner>() && CountPoints(Actor, TEXT("SpawnPoints")) > 0;
		}
		if (Key == TEXT("BerlinReichstagAlarm"))
		{
			return Actor.ActorHasTag(Key) && Actor.FindFunction(TEXT("PlaySiren")) != nullptr;
		}
		if (Key == TEXT("Coop.Manager"))
		{
			return Actor.GetClass()->GetName() == TEXT("BP_CoopMissionManager_C");
		}
		return (Key != TEXT("AirPatrol_South") || Actor.IsA<AEnemyAirPatrolBase>()) &&
			(Key != TEXT("RT_HeavyTankBattalion") || Actor.IsA<AEnemyBattalionMuster>()) &&
			(Key != TEXT("BLV_SturmovikSorties") || Actor.IsA<AEnemyRunwaySortieBase>()) &&
			(Key != TEXT("SupplyPoint_Crane") || Actor.IsA<ASupplyPoint>());
	}

	static bool HasChildren(const AActor& Actor, const FCoopMapRule& Rule, const FBox& Bounds)
	{
		TArray<FName> Required = Rule.Children;
		const FString Key = Rule.Key.ToString();
		if (Key.StartsWith(TEXT("Coop.Start.")))
		{
			Required.Append({TEXT("Camera"), TEXT("HQ"), TEXT("Alternate"), TEXT("Centre"), TEXT("North"),
				TEXT("South"), TEXT("CentreLine"), TEXT("NorthLine"), TEXT("SouthLine")});
		}
		if (Key.StartsWith(TEXT("Coop.Field.")))
		{
			Required.Append({TEXT("Resource"), TEXT("Harvest1"), TEXT("Harvest2")});
		}
		if (Key == TEXT("Coop.SovietHome"))
		{
			Required.Append({TEXT("Volume"), TEXT("HQ"), TEXT("Building"), TEXT("Metal"), TEXT("Radixite"),
				TEXT("TrainerExit"), TEXT("Defence")});
		}
		TInlineComponentArray<USceneComponent*> Components(&Actor);
		for (const FName Tag : Required)
		{
			int32 Matches = 0;
			for (const USceneComponent* Component : Components)
			{
				if (IsValid(Component) && Component->ComponentHasTag(Tag) && not Component->IsEditorOnly() &&
					Bounds.IsInsideOrOn(Component->GetComponentLocation()))
				{
					++Matches;
				}
			}
			if (Matches != 1)
			{
				return false;
			}
		}
		return true;
	}

	static FCoopMapFact Observe(const AActor& Actor, const FCoopMapRule& Rule, const FBox& Bounds)
	{
		FCoopMapFact Fact;
		Fact.Key = Rule.Key;
		const FName Id = PlacementId(Actor);
		Fact.bTag = (Rule.Tag.IsNone() || Actor.ActorHasTag(Rule.Tag)) &&
			(not Rule.Key.ToString().StartsWith(TEXT("Coop.")) || Actor.ActorHasTag(Rule.Key));
		const bool bNeedsId = Actor.IsA<AEnemyWaveSpawner>() || Actor.IsA<AEnemyAirPatrolBase>() ||
			Actor.IsA<AEnemyBattalionMuster>() || Actor.IsA<AEnemyRunwaySortieBase>();
		Fact.bType = Rule.ActorClass.Get() && Actor.IsA(Rule.ActorClass.Get()) && HasClass(Actor, Rule.Key)
			&& (not bNeedsId || Id == Rule.Key) && HasChildren(Actor, Rule, Bounds);
		Fact.bTransform = Actor.GetActorTransform().IsValid() && Bounds.IsInsideOrOn(Actor.GetActorLocation());
		for (const auto& Class : Rule.Components)
		{
			Fact.bType &= Class.Get() && Actor.GetComponentByClass(Class.Get()) != nullptr;
		}
		if (const auto* Placement = Cast<AEnemyPlacementActor>(&Actor))
		{
			Fact.bSoviet = true;
			Fact.Owner = Placement->EnemyPlayer;
		}
		else if (const auto* RTS = Actor.FindComponentByClass<URTSComponent>())
		{
			Fact.Owner = RTS->GetOwningPlayer();
		}
		Fact.bSoviet |= Rule.ExpectedOwner == 3 || Rule.Key == TEXT("RT_Base_Rus_Building_Factory_1");
		Fact.bType &= Rule.ExpectedOwner == INDEX_NONE || Rule.ExpectedOwner == Fact.Owner;
		Fact.Pads = CountPoints(Actor, TEXT("LandingPoints"));
		return Fact;
	}

	static FString AuditActors(const TArray<AActor*>& All, const ACoopBerlinBindings& Root)
	{
		const AActor* Factory = Root.Source(TEXT("RT_Base_Rus_Building_Factory_1")).Get();
		TSet<FName> Ids;
		int32 Managers = 0;
		for (const AActor* Actor : All)
		{
			if (Actor->IsA<AMissionManager>() || Actor->IsA<AEnemyController>() ||
				Actor->GetClass()->GetName().Contains(TEXT("SPR_Crane")))
			{
				return TEXT("UnauthorizedStart:") + Actor->GetName();
			}
			Managers += Actor->GetClass()->GetName() == TEXT("BP_CoopMissionManager_C");
			const auto* Placement = Cast<AEnemyPlacementActor>(Actor);
			if (not Placement)
			{
				continue;
			}
			if (not ReadyPlacement(*Placement, Factory))
			{
				return TEXT("ActiveOrUnlinked:") + Actor->GetName();
			}
			if (Placement->EnemyPlayer != 3)
			{
				return TEXT("SovietOwner:") + Actor->GetName();
			}
			const FName Id = PlacementId(*Actor);
			if (not Id.IsNone() && (Ids.Contains(Id) || Root.Source(Id).Get() != Actor))
			{
				return TEXT("DuplicateOrUnboundSpawner:") + Id.ToString();
			}
			Ids.Add(Id);
		}
		return Managers == 1 ? FString() : TEXT("ManagerCount");
	}

	static bool Catalogue(const TArray<FCoopMapCatalogue>& Entries, const bool bStages)
	{
		constexpr int32 StageCount = 16;
		TSet<int32> Ids;
		TSet<FSoftObjectPath> Paths;
		for (const FCoopMapCatalogue& Entry : Entries)
		{
			const FSoftObjectPath Path = Entry.Asset.ToSoftObjectPath();
			if (Entry.Id <= 0 || Ids.Contains(Entry.Id) || not Entry.Asset.Get() ||
				(bStages && (Entry.Id > StageCount || Paths.Contains(Path) ||
				not Path.ToString().Contains(TEXT("/COOP/Coop_Berlin/Stages/Mission_CoopBerlin_")) ||
				Path.ToString().Contains(TEXT("SupplyPoint")))))
			{
				return false;
			}
			Ids.Add(Entry.Id);
			Paths.Add(Path);
		}
		return bStages ? Entries.Num() == StageCount : not Entries.IsEmpty();
	}

	static bool Routes(const UCoopBerlinMap& Map)
	{
		TSet<FName> Seen;
		for (const FCoopRoute& Route : Map.Routes)
		{
			if (Route.Id.IsNone() || Seen.Contains(Route.Id) || Route.Legs.Num() < 2)
			{
				return false;
			}
			Seen.Add(Route.Id);
			for (const FVector& Point : Route.Legs)
			{
				if (Point.ContainsNaN() || not Map.Bounds.IsInsideOrOn(Point))
				{
					return false;
				}
			}
		}
		for (const TCHAR* Id : {TEXT("Centre1"), TEXT("North1"), TEXT("South1"), TEXT("Centre2"),
			TEXT("North2"), TEXT("South2"), TEXT("Truck1"), TEXT("Truck2"), TEXT("Rail1"), TEXT("Rail2")})
		{
			if (not Seen.Contains(FName(Id)))
			{
				return false;
			}
		}
		return true;
	}

	static FString Rules(const UCoopBerlinMap& Map, const ACoopBerlinBindings& Root, const TArray<AActor*>& All)
	{
		if (Root.Links.Num() != Map.Rules.Num() || Root.Source(TEXT("Coop.Bindings")).Get() != &Root)
		{
			return TEXT("BindingCount");
		}
		TArray<FCoopMapFact> Facts;
		TSet<const AActor*> Seen;
		for (const FCoopMapRule& Rule : Map.Rules)
		{
			const AActor* Actor = Root.Source(Rule.Key).Get();
			if (not Actor || not All.Contains(Actor) || Seen.Contains(Actor))
			{
				return TEXT("MissingOrDuplicateActor:") + Rule.Key.ToString();
			}
			Seen.Add(Actor);
			if (Rule.Key.ToString().StartsWith(TEXT("Coop.")) && All.ContainsByPredicate([&Rule, Actor](const AActor* Other)
			{
				return Actor != Other && Other->ActorHasTag(Rule.Key);
			}))
			{
				return TEXT("DuplicateTag:") + Rule.Key.ToString();
			}
			Facts.Add(Observe(*Actor, Rule, Map.Bounds));
		}
		return FCoopMapValidator::Check(Facts);
	}

	static FString Data(const UCoopBerlinMap& Map, const ACoopBerlinBindings& Root, FCoopEncounterProvider& Provider)
	{
		TArray<const UCoopEncounterData*> Assets;
		for (const auto& Entry : Map.Encounters)
		{
			Assets.Add(Entry.Get());
		}
		FString Error;
		if (not Provider.Install(Assets, Error) || Provider.Digest() != Map.ManifestDigest)
		{
			return TEXT("ManifestMismatch:") + Error;
		}
		const TArray<FCoopRecipe> Recipes = Provider.Recipes();
		for (const FCoopRecipe& Recipe : Recipes)
		{
			const AActor* Actor = Root.Source(*Recipe.Source).Get();
			if (not Actor || (not Recipe.Factory.IsEmpty() && not Root.Source(*Recipe.Factory).IsValid()) ||
				(not Recipe.Route.IsEmpty() && Root.Route(*Recipe.Route).IsEmpty()) ||
				(Actor->IsA<AEnemyWaveSpawner>() && CountPoints(*Actor, TEXT("SpawnPoints")) != Recipe.Points))
			{
				return TEXT("MissingSourceRouteOrFactory:") + Recipe.Source;
			}
		}
		return {};
	}
}

ACoopBerlinBindings* FCoopMapValidator::Bindings(UWorld& World)
{
	ACoopBerlinBindings* Result = nullptr;
	const TArray<AActor*> All = CoopLevel::Actors(World);
	for (AActor* Actor : All)
	{
		if (auto* Root = Cast<ACoopBerlinBindings>(Actor))
		{
			if (Result || Actor->GetLevel() != World.PersistentLevel)
			{
				return nullptr;
			}
			Result = Root;
		}
	}
	return Result;
}

FString FCoopMapValidator::Inspect(UWorld& World, FCoopEncounterProvider& Provider)
{
	const ACoopBerlinBindings* Root = Bindings(World);
	const UCoopBerlinMap* Map = Root ? Root->Definition.Get() : nullptr;
	if (not Map || not Map->Bounds.IsValid || Map->Bounds.Min.ContainsNaN() || Map->Bounds.Max.ContainsNaN() ||
		not CoopLevel::Catalogue(Map->Stages, true) || not CoopLevel::Catalogue(Map->Cues, false) ||
		not CoopLevel::Routes(*Map))
	{
		return TEXT("BindingsBoundsCatalogueOrRoutes");
	}
	const TArray<AActor*> All = CoopLevel::Actors(World);
	FString Error = CoopLevel::AuditActors(All, *Root);
	if (Error.IsEmpty())
	{
		Error = CoopLevel::Rules(*Map, *Root, All);
	}
	return Error.IsEmpty() ? CoopLevel::Data(*Map, *Root, Provider) : Error;
}
