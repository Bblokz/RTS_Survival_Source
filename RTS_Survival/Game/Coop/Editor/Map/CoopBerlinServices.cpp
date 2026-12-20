#include "../../Contracts/CoopMatchContext.h"

#if WITH_EDITOR
#include "../../Enemy/Scripts/CoopRecipeValidation.h"
#include "../../Enemy/Pressure/CoopPressureLedger.h"
#include "../../Players/Films/CoopFilmCatalogue.h"
#include "../../Missions/View/CoopMissionView.h"
#include "RTS_Survival/GlobalAbilitySystem/GlobalAbilities/GlobalAbility.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"
#include "Engine/World.h"
#include "Engine/Blueprint.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"

// Reuse the host's per-item checks even when the aggregate validators stop early.
namespace CoopMissionAudit
{
	bool Unsafe(const UEdGraphNode* Node, UClass* Context);
}

namespace CoopBindings
{
	bool Inventory(const UCoopBerlinMap& Map);
}

namespace CoopBridge
{
	ECoopSource Kind(ECoopGroup Group);
	FCoopDispatch Dispatch(const ACoopBerlinBindings& Root, const FCoopRecipe& Recipe,
		const FCoopJob& Job, int32 Launch, bool bPreview);
}

namespace CoopSavedMap
{
	template<class T>
	static const T* CatalogueAsset(const UCoopBerlinMap& Map, TArray<FString>& Problems)
	{
		const T* Result = nullptr;
		int32 Count = 0;
		for (const auto& Entry : Map.Dependencies)
		{
			if (const auto* Candidate = Cast<T>(Entry.Get()))
			{
				Result = Candidate;
				++Count;
			}
		}
		if (Count != 1)
		{
			Problems.Add(FString::Printf(TEXT("CatalogueCount:%s:%d"), *T::StaticClass()->GetName(), Count));
		}
		return Result;
	}

	static void MissingCues(const UCoopCueCatalogue& Cues, TArray<FString>& Problems)
	{
		for (int32 Id = 1; Id <= int32(EBerlinCue::Supply); ++Id)
		{
			if (not Cues.Entries.Contains(Id))
			{
				Problems.Add(FString::Printf(TEXT("MissingCue:%d"), Id));
			}
		}
	}

	static void Arrival(const UCoopBerlinArrival& Army, TArray<FString>& Problems)
	{
		if (Army.Ready())
		{
			return;
		}
		Problems.Add(TEXT("Arrival"));
		for (uint8 Id = 0; Id <= uint8(EBerlinArrivalUnit::Siege); ++Id)
		{
			if (not Army.Classes.FindRef(EBerlinArrivalUnit(Id)).Get())
			{
				Problems.Add(TEXT("ArrivalClass:") + StaticEnum<EBerlinArrivalUnit>()->GetNameStringByValue(Id));
			}
		}
	}

	static void Presentation(const UCoopBerlinMap& Map, TArray<FString>& Problems)
	{
		const auto* Cues = CatalogueAsset<UCoopCueCatalogue>(Map, Problems);
		if (Cues && not Cues->Validate())
		{
			MissingCues(*Cues, Problems);
		}
		const auto* Cuts = CatalogueAsset<UCoopFilmCatalogue>(Map, Problems);
		if (Cuts && not Cuts->Ready())
		{
			Problems.Add(TEXT("Films"));
			if (not Cuts->Opening.Ready())
			{
				Problems.Add(TEXT("Film:Opening"));
			}
			if (not Cuts->Reichstag.Ready())
			{
				Problems.Add(TEXT("Film:Reichstag"));
			}
			if (not Cuts->Sturmovik.Ready())
			{
				Problems.Add(TEXT("Film:Sturmovik"));
			}
		}
		const auto* Army = CatalogueAsset<UCoopBerlinArrival>(Map, Problems);
		if (Army)
		{
			Arrival(*Army, Problems);
		}
	}

	static void Nodes(const UEdGraph& Graph, UClass* Class, TArray<FString>& Problems)
	{
		for (const auto& Node : Graph.Nodes)
		{
			if (not IsValid(Node) || CoopMissionAudit::Unsafe(Node.Get(), Class))
			{
				Problems.Add(TEXT("Graph:") + Graph.GetPathName() + TEXT(".") + GetNameSafe(Node.Get()));
			}
		}
	}

	static void Graph(UClass* Class, TArray<FString>& Problems)
	{
		if (not IsValid(Class))
		{
			return;
		}
		const auto* Blueprint = Cast<UBlueprint>(Class->ClassGeneratedBy);
		if (not IsValid(Blueprint))
		{
			Problems.Add(TEXT("MissingBlueprint:") + Class->GetPathName());
			return;
		}
		if (Blueprint->Status == BS_Error)
		{
			Problems.Add(TEXT("BlueprintError:") + Class->GetPathName());
		}
		TArray<UEdGraph*> Graphs;
		Blueprint->GetAllGraphs(Graphs);
		for (const auto* Item : Graphs)
		{
			if (not IsValid(Item))
			{
				Problems.Add(TEXT("MissingGraph:") + Class->GetPathName());
				continue;
			}
			Nodes(*Item, Class, Problems);
		}
	}

	static void Stages(const ACoopMissionManager* Host, const UCoopBerlinMap* Map, TArray<FString>& Problems)
	{
		if (not Host || not Host->ValidateStages())
		{
			Problems.Add(TEXT("Stages"));
		}
		if (Host)
		{
			Graph(Host->GetClass(), Problems);
		}
		for (int32 Id = 1; Id <= int32(FBerlinRules::StageCount); ++Id)
		{
			const auto* Stage = Host ? Host->FindStage(Id) : nullptr;
			const auto* Entry = Map ? Map->Stages.FindByPredicate([Id](const FCoopMapCatalogue& Item)
			{
				return Item.Id == Id;
			}) : nullptr;
			auto* Type = Entry ? Cast<UClass>(Entry->Asset.Get()) : nullptr;
			if (not Stage || not Type || Stage->GetClass() != Type
				|| Type->GetName() != TEXT("Mission_CoopBerlin_") + ACoopMissionManager::Suffix(Id) + TEXT("_C")
				|| Stage->GetOuter() != Host || Stage->CompletionMs < 0
				|| (not Stage->bCoopHidden && Stage->CoopTitle.IsEmpty()))
			{
				Problems.Add(FString::Printf(TEXT("StageBinding:%d"), Id));
			}
			Graph(Type, Problems);
			if (Stage && Stage->GetClass() != Type)
			{
				Graph(Stage->GetClass(), Problems);
			}
		}
	}

	static void Coverage(const TArray<FCoopRecipe>& Recipes, TArray<FString>& Problems)
	{
		TSet<FString> Sources =
		{
			TEXT("BerlinPatrol_Central"), TEXT("BerlinPatrol_North"), TEXT("BerlinPatrol_South"),
			TEXT("RT_AttackWaves"), TEXT("AirPatrol_South"), TEXT("BLV_SturmovikSorties"),
			TEXT("RT_HeavyTankBattalion"), TEXT("RY_Rail_Main"), TEXT("ForgeStation")
		};
		TSet<FString> Present;
		for (const auto& Recipe : Recipes)
		{
			Sources.Add(Recipe.Source);
			const FString Key = FString::Printf(TEXT("%s:%d"), *Recipe.Source, int32(Recipe.Difficulty));
			if (Present.Contains(Key))
			{
				Problems.Add(TEXT("DuplicateSource:") + Key);
			}
			Present.Add(Key);
		}
		for (const FString& Source : Sources)
		{
			for (int32 Id = 0; Id <= int32(ERTSGameDifficulty::Ironman); ++Id)
			{
				const FString Key = FString::Printf(TEXT("%s:%d"), *Source, Id);
				if (not Present.Contains(Key))
				{
					Problems.Add(TEXT("MissingDifficulty:") + Key);
				}
			}
		}
	}

	static void Source(const ACoopBerlinBindings& Root, const UCoopBerlinMap& Map, const FCoopRecipe& Recipe,
		TArray<FString>& Problems)
	{
		const FString Key = FString::Printf(TEXT("%s:%d"), *Recipe.Source, int32(Recipe.Difficulty));
		const auto* Area = Map.AlarmAreas.Find(Recipe.Difficulty);
		if (not Area || Area->Centre.ContainsNaN() || not FMath::IsFinite(Area->North)
			|| not FMath::IsFinite(Area->Radius) || Area->Radius <= 0
			|| Area->Aircraft.ContainsByPredicate([](const auto& Type)
			{
				return not Type.Get();
			}) || not Map.RoofGuns.Contains(Recipe.Difficulty) || not Root.Source(*Recipe.Source).Get())
		{
			Problems.Add(TEXT("SourceSettings:") + Key);
		}
		FString Error;
		if (not CoopEncounter::Validate(Recipe, Error))
		{
			Problems.Add(Error + TEXT(":") + Key);
			return;
		}
		const FCoopEnemyLimits Limits{Recipe.Difficulty, ESkirmishPersonality::Balanced};
		for (int32 Wave = 1; Wave <= Recipe.Waves; ++Wave)
		{
			const auto Job = CoopEncounter::Resolve(Recipe, {CoopEncounter::GoldenSeed, 1, Wave});
			const auto Preview = CoopBridge::Dispatch(Root, Recipe, Job, Wave - 1, true);
			const auto Fault = CoopEnemy::Validate(CoopBridge::Kind(Recipe.Group), Preview, Limits.Pressure(0));
			if (not Fault.IsNone())
			{
				Problems.Add(FString::Printf(TEXT("%s:%s:wave=%d"), *Fault.ToString(), *Key, Wave));
			}
		}
	}

	static void Sources(const ACoopBerlinBindings& Root, const UCoopBerlinMap& Map, TArray<FString>& Problems)
	{
		TArray<FCoopRecipe> Recipes;
		for (const auto& Entry : Map.Encounters)
		{
			const auto* Asset = Entry.Get();
			if (not Asset)
			{
				Problems.Add(TEXT("MissingEncounter:") + Entry.ToString());
				continue;
			}
			if (Asset->Seal.IsEmpty() || Asset->Seal != CoopData::Digest(Asset->Content)
				|| Asset->GetPathName() != CoopData::Path(Asset->Content.Name))
			{
				Problems.Add(TEXT("MissingOrEditedOutput:") + Asset->GetPathName());
			}
			for (const auto& Row : Asset->Content.Rows)
			{
				Recipes.Add(Row.Recipe);
			}
		}
		Coverage(Recipes, Problems);
		for (const auto& Recipe : Recipes)
		{
			Source(Root, Map, Recipe, Problems);
		}
	}

	void Services(UWorld& World, FCoopBerlinGate& Gate, TArray<FString>& Problems)
	{
		auto* Root = FCoopMapValidator::Bindings(World);
		if (not Root)
		{
			return;
		}
		const auto* Map = Root->Definition.Get();
		Stages(Cast<ACoopMissionManager>(Root->Source(TEXT("Coop.Manager")).Get()), Map, Problems);
		const auto* Crane = Cast<ASupplyPoint>(Root->Source(TEXT("SupplyPoint_Crane")).Get());
		const auto* Relay = Cast<ASupplyPoint>(Root->Source(TEXT("BP_Berlin_RelayFlag")).Get());
		if (not Crane || Crane->GetOwningPlayer() || not Crane->GetSupplyPointSettings().bRunsSupplies)
		{
			Problems.Add(TEXT("SupplyPoint_Crane"));
		}
		if (Relay && Relay->GetSupplyPointSettings().bRunsSupplies)
		{
			Problems.Add(TEXT("RelayRunsSupplies"));
		}
		if (not Map)
		{
			return;
		}
		if (not Map->SovietController.Get())
		{
			Problems.Add(TEXT("SovietController"));
		}
		if (not CoopBindings::Inventory(*Map))
		{
			Problems.Add(TEXT("StageInventory"));
		}
		Presentation(*Map, Problems);
		Sources(*Root, *Map, Problems);
		Gate.Error.Reset();
		if (not FCoopMatchContext::CheckSources(*Root, Gate) && not Gate.Error.IsEmpty())
		{
			Problems.Add(Gate.Error);
		}
	}
}
#endif
