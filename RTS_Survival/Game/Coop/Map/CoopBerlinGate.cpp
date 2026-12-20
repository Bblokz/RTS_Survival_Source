#include "../Contracts/CoopMatchContext.h"
#include "CoopBerlinBindings.h"

#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"
#include "RTS_Survival/Resources/Resource.h"
#include "UObject/UnrealType.h"

void FCoopBerlinGate::Include(const FSoftObjectPath& Path)
{
	if (Path.IsNull() || M_Known.Contains(Path))
	{
		return;
	}
	const FString Key = Path.ToString();
	if (not Path.IsValid() || Path.IsSubobject() || Key.Contains(TEXT("/GerCampaign/")) ||
		Key.Contains(TEXT("/GerMissions/")) || Key.Contains(TEXT("/Missions/Berlin/")))
	{
		Error = TEXT("ForbiddenDependency:") + Key;
#if WITH_EDITOR
		M_LoadProblems.AddUnique(Error);
#endif
		return;
	}
	M_Known.Add(Path);
	M_Pending.Add(Path);
}

void FCoopBerlinGate::Scan(const UObject& Object)
{
	if (const auto* Data = Cast<UCoopEncounterData>(&Object))
	{
		for (const FString& Path : Data->Content.Dependencies)
		{
			Include(FSoftObjectPath(Path));
		}
	}
	for (FPropertyValueIterator It(FSoftObjectProperty::StaticClass(), Object.GetClass(), &Object); It; ++It)
	{
		const auto& Pair = *It;
		if (Pair.Key->HasAnyPropertyFlags(CPF_Transient | CPF_EditorOnly | CPF_Deprecated))
		{
			continue;
		}
		const auto* Field = CastFieldChecked<FSoftObjectProperty>(Pair.Key);
		if (Field->PropertyClass != UWorld::StaticClass())
		{
			Include(Field->GetPropertyValue(Pair.Value).ToSoftObjectPath());
		}
	}
}

bool FCoopBerlinGate::Discover(UWorld& World)
{
	const ACoopBerlinBindings* Root = FCoopMapValidator::Bindings(World);
	if (not Root || Root->Definition.IsNull() ||
		Root->Definition.ToSoftObjectPath().GetAssetName() != TEXT("DA_CoopBerlin_Map"))
	{
		Error = TEXT("MissingOrDuplicateBindings");
		return false;
	}
	Include(Root->Definition.ToSoftObjectPath());
	for (const FCoopMapLink& Link : Root->Links)
	{
		const AActor* Target = Link.Target.Get();
		if (not Target)
		{
			Error = TEXT("MissingBinding:") + Link.Key.ToString();
			return false;
		}
		// Resources pick a random collapse model at level start, so only their class is the same on both machines.
		const UObject* Source = Target;
		if (Target->IsA<ACPPResourceMaster>())
		{
			Source = Target->GetClass()->GetDefaultObject();
		}
		Scan(*Source);
	}
	return Error.IsEmpty();
}

bool FCoopBerlinGate::Finish(UWorld& World)
{
	Error = FCoopMapValidator::Inspect(World, Provider);
	if (not Error.IsEmpty())
	{
		return false;
	}
	FRTSStartWire Bytes;
	Bytes.PutText(Provider.Digest());
	TArray<FString> Paths;
	for (const FSoftObjectPath& Path : M_Known)
	{
		Paths.Add(Path.ToString());
	}
	Paths.Sort();
	for (const FString& Path : Paths)
	{
		Bytes.PutText(Path);
		const UObject* Asset = FSoftObjectPath(Path).ResolveObject();
		if (not IsValid(Asset))
		{
			Error = TEXT("MissingDependency:") + Path;
			return false;
		}
		Packages.AddUnique(Asset->GetOutermost()->GetName());
	}
	if (not Bytes.bValid)
	{
		Error = TEXT("MapDigestOverflow");
		return false;
	}
	Digest = Bytes.Digest();
	return true;
}

bool FCoopBerlinGate::Poll(UWorld& World)
{
	if (not Error.IsEmpty() || not Digest.IsEmpty())
	{
		return Error.IsEmpty();
	}
	if (M_Known.IsEmpty() && not Discover(World))
	{
		return false;
	}
	if (not M_Resident.IsEmpty())
	{
		if (not M_Resident.Last()->HasLoadCompleted())
		{
			return false;
		}
		const TArray<FSoftObjectPath> Batch = MoveTemp(M_Pending);
		M_Pending.Reset();
		for (const FSoftObjectPath& Path : Batch)
		{
			UObject* Loaded = Path.ResolveObject();
			if (not IsValid(Loaded) || Loaded->GetPathName() != Path.ToString())
			{
				Error = TEXT("UnresolvedOrRedirected:") + Path.ToString();
				return false;
			}
			const UClass* Class = Cast<UClass>(Loaded);
			Scan(Class ? *Class->GetDefaultObject() : *Loaded);
		}
	}
	if (not Error.IsEmpty() || M_Pending.IsEmpty())
	{
		if (not Error.IsEmpty() || not Finish(World))
		{
			return false;
		}
		if (not FCoopMatchContext::Validate(World, *this))
		{
			if (Error.IsEmpty())
			{
				Error = TEXT("BerlinServiceBindings");
			}
			return false;
		}
		return true;
	}
	FStreamableManager& Stream = UAssetManager::GetStreamableManager();
	auto Handle = IsRunningCommandlet() ? Stream.RequestSyncLoad(M_Pending)
		: Stream.RequestAsyncLoad(M_Pending, FStreamableDelegate());
	if (not Handle)
	{
		Error = TEXT("DependencyLoadFailed");
		return false;
	}
	M_Resident.Add(MoveTemp(Handle));
	return false;
}

#if WITH_EDITOR
TArray<FString> FCoopBerlinGate::LoadForAudit(UWorld& World)
{
	const ACoopBerlinBindings* Root = FCoopMapValidator::Bindings(World);
	if (not Root)
	{
		M_LoadProblems.Add(TEXT("MissingOrDuplicateBindings"));
		return MoveTemp(M_LoadProblems);
	}
	if (Root->Definition.ToSoftObjectPath().GetAssetName() != TEXT("DA_CoopBerlin_Map"))
	{
		M_LoadProblems.Add(TEXT("MissingOrDuplicateBindings"));
	}
	Include(Root->Definition.ToSoftObjectPath());
	for (const FCoopMapLink& Link : Root->Links)
	{
		if (const AActor* Target = Link.Target.Get())
		{
			Scan(*Target);
			continue;
		}
		M_LoadProblems.Add(TEXT("MissingBinding:") + Link.Key.ToString());
	}
	for (int32 Index = 0; Index < M_Pending.Num(); ++Index)
	{
		const FSoftObjectPath Path = M_Pending[Index];
		Packages.AddUnique(Path.GetLongPackageName());
		auto Handle = UAssetManager::GetStreamableManager().RequestSyncLoad(Path);
		UObject* Loaded = Path.ResolveObject();
		if (not Handle || not IsValid(Loaded) || Loaded->GetPathName() != Path.ToString())
		{
			M_LoadProblems.Add(TEXT("UnresolvedOrRedirected:") + Path.ToString());
			continue;
		}
		M_Resident.Add(MoveTemp(Handle));
		const UClass* Class = Cast<UClass>(Loaded);
		Scan(Class ? *Class->GetDefaultObject() : *Loaded);
	}
	return MoveTemp(M_LoadProblems);
}
#endif
