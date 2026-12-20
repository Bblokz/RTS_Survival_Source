#include "CoopBerlinMapCommandlet.h"

#if WITH_EDITOR
#include "../../Map/CoopBerlinBindings.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"

namespace CoopSavedMap
{
	constexpr auto PackageName = TEXT("/Game/RTS_Survival/Maps/COOP/Coop_Berlin");
	void Services(UWorld& World, FCoopBerlinGate& Gate, TArray<FString>& Problems);

	static FString Chain(const TMap<FName, FName>& Parents, FName Key, FString Path)
	{
		while (not Key.IsNone())
		{
			Path = Key.ToString() + TEXT(" -> ") + Path;
			Key = Parents.FindRef(Key);
		}
		return Path;
	}

	static void Visit(IAssetRegistry& Registry, const FName Key, TMap<FName, FName>& Parents,
		TArray<FName>& Queue, TArray<FString>& Problems)
	{
		TArray<FName> Children;
		Registry.GetDependencies(Key, Children, UE::AssetRegistry::EDependencyCategory::Package);
		Children.Sort(FNameLexicalLess());
		for (const FName Child : Children)
		{
			const FString Path = Child.ToString();
			if (Path.Contains(TEXT("/GerCampaign/")) || Path.Contains(TEXT("/GerMissions/")))
			{
				Problems.Add(TEXT("SoloDependency:") + Chain(Parents, Key, Path));
				continue;
			}
			if (Parents.Contains(Child) || Path.StartsWith(TEXT("/Script/")))
			{
				continue;
			}
			if (Path.StartsWith(TEXT("/Game/")) && not FPackageName::DoesPackageExist(Path))
			{
				// Shared game content has old dead references that single player ships with; only co-op's own are a fault.
				const FString Referencer = Key.ToString();
				if (Referencer.Contains(TEXT("/COOP/")))
				{
					Problems.Add(TEXT("MissingDependency:") + Chain(Parents, Key, Path));
				}
				else
				{
					UE_LOG(LogTemp, Display, TEXT("COOPMAP shared dead reference %s in %s"), *Path, *Referencer);
				}
				continue;
			}
			Parents.Add(Child, Key);
			Queue.Add(Child);
		}
	}

	static void Dependencies(const FCoopBerlinGate& Gate, TArray<FString>& Problems)
	{
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		Registry.SearchAllAssets(true);
		TMap<FName, FName> Parents;
		TArray<FName> Queue;
		TArray<FString> Roots = Gate.Packages;
		Roots.Insert(FString(PackageName), 0);
		for (const FString& Root : Roots)
		{
			const FName Key(*Root);
			if (Parents.Contains(Key))
			{
				continue;
			}
			Parents.Add(Key, NAME_None);
			Queue.Reset();
			Queue.Add(Key);
			for (int32 Index = 0; Index < Queue.Num(); ++Index)
			{
				Visit(Registry, Queue[Index], Parents, Queue, Problems);
			}
		}
	}

	void Audit(UWorld& World, TArray<FString>& Problems)
	{
		FCoopBerlinGate Gate;
		Problems.Append(Gate.LoadForAudit(World));
		Problems.Append(FCoopMapValidator::InspectAll(World, Gate.Provider));
		Services(World, Gate, Problems);
		Dependencies(Gate, Problems);
	}

	static bool Startup(UWorld& World, FCoopBerlinGate& Gate, TArray<FString>& Problems)
	{
		constexpr int32 MaxDependencyDepth = 256;
		for (int32 Depth = 0; Depth < MaxDependencyDepth && Gate.Error.IsEmpty(); ++Depth)
		{
			if (Gate.Poll(World))
			{
				UE_LOG(LogTemp, Display, TEXT("CoopBerlinMap digest=%s"), *Gate.Digest);
				return true;
			}
		}
		Problems.Add(Gate.Error.IsEmpty() ? FString(TEXT("DependencyDepthExceeded")) : Gate.Error);
		return false;
	}

	static UWorld* Load(TArray<FString>& Problems)
	{
		UPackage* Package = LoadPackage(nullptr, PackageName, LOAD_None);
		UWorld* World = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
		if (not World || not World->PersistentLevel || World->GetOutermost()->GetName() != PackageName)
		{
			Problems.Add(TEXT("Missing or redirected Coop_Berlin"));
			return nullptr;
		}
		for (const ULevelStreaming* Streaming : World->GetStreamingLevels())
		{
			const FString Name = Streaming ? Streaming->GetWorldAssetPackageName() : FString();
			UPackage* Sub = Name.IsEmpty() ? nullptr : LoadPackage(nullptr, *Name, LOAD_None);
			UWorld* Child = Sub ? UWorld::FindWorldInPackage(Sub) : nullptr;
			if (not Child || not Child->PersistentLevel || Child->GetOutermost()->GetName() != Name)
			{
				Problems.Add(TEXT("Missing or redirected Berlin sublevel:") + Name);
			}
		}
		return World;
	}
}
#endif

int32 UCoopBerlinMapCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace CoopSavedMap;
	const bool bAll = FParse::Param(*Params, TEXT("All"));
	TArray<FString> Problems;
	UWorld* World = Load(Problems);
	if (World && (bAll || Problems.IsEmpty()))
	{
		FCoopBerlinGate Gate;
		const bool bPassed = Startup(*World, Gate, Problems);
		if (bAll)
		{
			Audit(*World, Problems);
		}
		else if (bPassed)
		{
			Dependencies(Gate, Problems);
		}
	}
	if (bAll && not World)
	{
		Dependencies(FCoopBerlinGate(), Problems);
	}
	if (bAll)
	{
		TSet<FString> Printed;
		for (const FString& Problem : Problems)
		{
			if (not Printed.Contains(Problem))
			{
				UE_LOG(LogTemp, Error, TEXT("COOPMAP problem=%s"), *Problem);
				Printed.Add(Problem);
			}
		}
		UE_LOG(LogTemp, Display, TEXT("COOPMAP count=%d"), Printed.Num());
	}
	else if (not Problems.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("CoopBerlinMap validation failed %s"), *Problems[0]);
	}
	return Problems.IsEmpty() ? 0 : 1;
#else
	return 1;
#endif
}
