#include "CoopBerlinMapCommandlet.h"

#if WITH_EDITOR
#include "../../Map/CoopBerlinBindings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Level.h"
#include "Misc/PackageName.h"
#include "Engine/LevelStreaming.h"
#include "Engine/World.h"

namespace CoopSavedMap
{
	static bool Dependencies(const FCoopBerlinGate& Gate, const FString& Package)
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		Registry.SearchAllAssets(true);
		TArray<FString> Queue = Gate.Packages;
		Queue.Add(Package);
		TSet<FName> Visited;
		while (not Queue.IsEmpty())
		{
			const FName Key(*Queue.Pop());
			if (Visited.Contains(Key))
			{
				continue;
			}
			Visited.Add(Key);
			TArray<FName> Children;
			Registry.GetDependencies(Key, Children, UE::AssetRegistry::EDependencyCategory::Package);
			for (const FName Child : Children)
			{
				const FString Path = Child.ToString();
				if (Path.Contains(TEXT("/GerCampaign/")) || Path.Contains(TEXT("/GerMissions/")) ||
					(Path.StartsWith(TEXT("/Game/")) && not FPackageName::DoesPackageExist(Path)))
				{
					UE_LOG(LogTemp, Error, TEXT("Missing or solo dependency %s -> %s"), *Key.ToString(), *Path);
					return false;
				}
				if (Path.StartsWith(TEXT("/Game/")))
				{
					Queue.Add(Path);
				}
			}
		}
		return true;
	}
}
#endif

int32 UCoopBerlinMapCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	const FString Map = TEXT("/Game/RTS_Survival/Maps/COOP/Coop_Berlin");
	UPackage* Package = LoadPackage(nullptr, *Map, LOAD_None);
	UWorld* World = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
	if (not World || not World->PersistentLevel || World->GetOutermost()->GetName() != Map)
	{
		UE_LOG(LogTemp, Error, TEXT("Missing or redirected Coop_Berlin"));
		return 1;
	}
	for (const ULevelStreaming* Streaming : World->GetStreamingLevels())
	{
		UPackage* Sub = Streaming ? LoadPackage(nullptr, *Streaming->GetWorldAssetPackageName(), LOAD_None) : nullptr;
		UWorld* Child = Sub ? UWorld::FindWorldInPackage(Sub) : nullptr;
		if (not Child || not Child->PersistentLevel)
		{
			UE_LOG(LogTemp, Error, TEXT("Missing Berlin sublevel"));
			return 1;
		}
	}
	FCoopBerlinGate Gate;
	constexpr int32 MaxDependencyDepth = 256;
	for (int32 Depth = 0; Depth < MaxDependencyDepth && Gate.Error.IsEmpty(); ++Depth)
	{
		if (Gate.Poll(*World))
		{
			UE_LOG(LogTemp, Display, TEXT("CoopBerlinMap digest=%s"), *Gate.Digest);
			return CoopSavedMap::Dependencies(Gate, Map) ? 0 : 1;
		}
	}
	UE_LOG(LogTemp, Error, TEXT("CoopBerlinMap validation failed %s"), *Gate.Error);
#endif
	return 1;
}
