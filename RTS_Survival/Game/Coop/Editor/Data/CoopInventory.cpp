#include "CoopBerlinDataCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/World.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "RTS_Survival/Enemy/MissionPlacement/EnemyPlacementActor.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "UObject/UnrealType.h"

namespace CoopBake
{
	static bool Record(FInputs& Inputs, const FString& Package)
	{
		FString File;
		TArray<uint8> Bytes;
		if (not FPackageName::DoesPackageExist(Package, &File) || not FFileHelper::LoadFileToArray(Bytes, *File))
		{
			Inputs.Error = TEXT("UnreadableInput:") + Package;
			return false;
		}
		Inputs.Manifest.Inputs.AddUnique(Package + TEXT("=") + FRTSStartWire::Hash(Bytes));
		return true;
	}

	static void InspectGraph(FInputs& Inputs, const UEdGraph& Graph)
	{
		for (const UEdGraphNode* Node : Graph.Nodes)
		{
			if (not IsValid(Node))
			{
				continue;
			}
			const FString Key = Graph.GetPathName() + TEXT("#") + Node->NodeGuid.ToString();
			Inputs.Nodes.Add(Key);
			const FString Title = Node->GetNodeTitle(ENodeTitleType::ListView).ToString();
			if (Title.Contains(TEXT("Spawn")) || Title.Contains(TEXT("Drop")) || Title.Contains(TEXT("Wave"))
				|| Title.Contains(TEXT("Patrol")) || Title.Contains(TEXT("Strongpoint")))
			{
				Inputs.Required.Add(Key);
				UE_LOG(LogTemp, Display, TEXT("ReviewNode %s %s"), *Key, *Title);
			}
		}
	}

	static bool InspectAsset(FInputs& Inputs, const FAssetData& Data)
	{
		const FString Package = Data.PackageName.ToString();
		if (not Record(Inputs, Package))
		{
			return false;
		}
		UObject* Asset = Data.GetAsset();
		if (not IsValid(Asset) || Asset->GetOutermost()->GetName() != Package)
		{
			Inputs.Error = TEXT("MissingOrRedirected:") + Package;
			return false;
		}
		if (UBlueprint* Blueprint = Cast<UBlueprint>(Asset))
		{
			TArray<UEdGraph*> Graphs;
			Blueprint->GetAllGraphs(Graphs);
			for (const UEdGraph* Graph : Graphs)
			{
				if (IsValid(Graph))
				{
					InspectGraph(Inputs, *Graph);
				}
			}
		}
		if (Package.StartsWith(FString(Solo) + TEXT("DataAssets/")))
		{
			Inputs.Required.Add(Package);
			Inputs.KeepAlive.Emplace(Asset);
			Inputs.Assets.Add(Package, Asset);
		}
		return true;
	}

	static bool InspectLevel(FInputs& Inputs, const FString& PackageName)
	{
		if (not Record(Inputs, PackageName))
		{
			return false;
		}
		UPackage* Package = LoadPackage(nullptr, *PackageName, LOAD_None);
		UWorld* World = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
		if (not World || not World->PersistentLevel || World->IsPartitionedWorld())
		{
			Inputs.Error = TEXT("MissingOrPartitionedSource:") + PackageName;
			return false;
		}
		Inputs.KeepAlive.Emplace(World);
		for (AActor* Actor : World->PersistentLevel->Actors)
		{
			if (not IsValid(Actor))
			{
				continue;
			}
			if (Actor->IsPackageExternal() && not Record(Inputs, Actor->GetPackage()->GetName()))
			{
				return false;
			}
			if (Actor->IsA<AEnemyPlacementActor>() || Actor->GetClass()->GetName().Contains(TEXT("Spawn")))
			{
				Inputs.Required.Add(Actor->GetPathName());
				Inputs.Placements.Add(Actor->GetPathName(), Actor);
			}
		}
		if (PackageName == Map)
		{
			for (const ULevelStreaming* Level : World->GetStreamingLevels())
			{
				if (not Level || not InspectLevel(Inputs, Level->GetWorldAssetPackageName()))
				{
					return false;
				}
			}
		}
		return true;
	}

	static bool ReadReview(FInputs& Inputs, const FString& Revision)
	{
		const FString Filename = FPaths::ProjectContentDir() / FString(CoopData::Root).RightChop(
			FCString::Strlen(TEXT("/Game/"))) / TEXT("Overrides/Berlin.json");
		FString Json;
		if (not FFileHelper::LoadFileToString(Json, *Filename) ||
			not FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Inputs.Review) ||
			Inputs.Review.Inventory != Revision)
		{
			Inputs.Error = TEXT("MissingOrStaleReview:") + Filename;
			return false;
		}
		FString Normalized;
		if (not FJsonObjectConverter::UStructToJsonObjectString(Inputs.Review, Normalized, 0, 0, 0, nullptr, false))
		{
			Inputs.Error = TEXT("ReviewSerialization");
			return false;
		}
		Inputs.Manifest.ReviewDigest = CoopData::Hash(Normalized);
		Inputs.Manifest.Dependencies = Inputs.Review.Dependencies;
		TSet<FString> Seen;
		for (const FCoopReviewEntry& Entry : Inputs.Review.Entries)
		{
			const FString Key = Entry.NodeId.IsEmpty() ? Entry.Origin : Entry.Origin + TEXT("#") + Entry.NodeId;
			if (Seen.Contains(Key) || Entry.Revision != Revision || Entry.Reason.IsEmpty() ||
				(not Inputs.Required.Contains(Key) && not Inputs.Nodes.Contains(Key)))
			{
				Inputs.Error = TEXT("DuplicateForeignOrStale:") + Key;
				return false;
			}
			Seen.Add(Key);
			if (Entry.Disposition == TEXT("Exclude"))
			{
				Inputs.Manifest.Exclusions.Add(Key + TEXT("=") + Entry.Reason);
			}
		}
		for (const FString& Key : Inputs.Required)
		{
			if (not Seen.Contains(Key))
			{
				Inputs.Error = TEXT("Unclassified:") + Key;
				return false;
			}
		}
		return true;
	}

	bool Inventory(FInputs& Inputs)
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		const FString Folder = FString(Solo).LeftChop(1);
		Registry.ScanPathsSynchronous({Folder}, true);
		TArray<FAssetData> Assets;
		Registry.GetAssetsByPath(FName(*Folder), Assets, true, true);
		if (Assets.IsEmpty() || not InspectLevel(Inputs, Map))
		{
			return false;
		}
		for (const FAssetData& Data : Assets)
		{
			if (not InspectAsset(Inputs, Data))
			{
				return false;
			}
		}
		Inputs.Manifest.Inputs.Sort();
		const FString Revision = CoopData::Hash(FString::Join(Inputs.Manifest.Inputs, TEXT("\n")));
		UE_LOG(LogTemp, Display, TEXT("BerlinInventory %s"), *Revision);
		TArray<FString> Required = Inputs.Required.Array();
		Required.Sort();
		for (const FString& Key : Required)
		{
			UE_LOG(LogTemp, Display, TEXT("BerlinReview %s"), *Key);
		}
		return ReadReview(Inputs, Revision);
	}
}
#endif
