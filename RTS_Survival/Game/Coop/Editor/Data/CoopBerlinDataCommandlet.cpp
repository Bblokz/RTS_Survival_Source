#include "CoopBerlinDataCommandlet.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

namespace CoopBake
{
	static bool Plan(const FCoopBundle& Bundle, const bool bGenerate, TArray<FString>& Changes, FString& Error)
	{
		const FString Package = FString(CoopData::Generated) + Bundle.Name;
		const FString Path = CoopData::Path(Bundle.Name);
		const FString Digest = CoopData::Digest(Bundle);
		if (Digest.IsEmpty())
		{
			Error = TEXT("Serialization:") + Path;
			return false;
		}
		if (FPackageName::DoesPackageExist(Package))
		{
			const auto* Asset = LoadObject<UCoopEncounterData>(nullptr, *Path);
			if (not Asset || Asset->GetPathName() != Path || Asset->Content.Name != Bundle.Name ||
				Asset->Seal != CoopData::Digest(Asset->Content))
			{
				Error = TEXT("EditedOrForeignOutput:") + Path;
				return false;
			}
			if (Asset->Seal == Digest)
			{
				return true;
			}
		}
		if (not bGenerate)
		{
			Error = TEXT("StaleOrMissingOutput:") + Path;
			return false;
		}
		Changes.Add(Bundle.Name);
		return true;
	}

	static bool Save(const FCoopBundle& Bundle, FString& Error)
	{
		const FString PackageName = FString(CoopData::Generated) + Bundle.Name;
		UPackage* Package = CreatePackage(*PackageName);
		if (not Package)
		{
			Error = TEXT("Package:") + PackageName;
			return false;
		}
		Package->FullyLoad();
		const FString Name = FPackageName::GetShortName(PackageName);
		auto* Asset = FindObject<UCoopEncounterData>(Package, *Name);
		if (not Asset)
		{
			Asset = NewObject<UCoopEncounterData>(Package, *Name, RF_Public | RF_Standalone);
			FAssetRegistryModule::AssetCreated(Asset);
		}
		Asset->Content = Bundle;
		Asset->Seal = CoopData::Digest(Bundle);
		const FString File = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (not UPackage::SavePackage(Package, Asset, *File, Args))
		{
			Error = TEXT("Save:") + PackageName;
			return false;
		}
		return true;
	}

	static bool Publish(FInputs& Inputs, const bool bGenerate)
	{
		TArray<FString> Changes;
		for (const auto& Pair : Inputs.Bundles)
		{
			if (not Plan(Pair.Value, bGenerate, Changes, Inputs.Error))
			{
				return false;
			}
			Inputs.Manifest.Outputs.Add(Pair.Key + TEXT("=") + CoopData::Digest(Pair.Value));
		}
		Inputs.Manifest.Outputs.Sort();
		Inputs.Manifest.Name = TEXT("Manifest");
		Changes.Sort();
		if (not Plan(Inputs.Manifest, bGenerate, Changes, Inputs.Error))
		{
			return false;
		}
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		const FString Folder = FString(CoopData::Root) + TEXT("Generated");
		Registry.ScanPathsSynchronous({Folder}, true);
		TArray<FAssetData> Existing;
		Registry.GetAssetsByPath(FName(*Folder), Existing, true, true);
		for (const FAssetData& Data : Existing)
		{
			const FString Package = Data.PackageName.ToString();
			if (not Package.StartsWith(CoopData::Generated) ||
				(not Inputs.Bundles.Contains(Package.Mid(FCString::Strlen(CoopData::Generated))) &&
				Package != FString(CoopData::Generated) + Inputs.Manifest.Name))
			{
				UE_LOG(LogTemp, Warning, TEXT("Obsolete or foreign generated package %s"), *Package);
			}
		}
		for (const FString& Name : Changes)
		{
			if (not Save(Name == Inputs.Manifest.Name ? Inputs.Manifest : Inputs.Bundles.FindChecked(Name), Inputs.Error))
			{
				return false;
			}
		}
		UE_LOG(LogTemp, Display, TEXT("CoopBerlinData changed=%d digest=%s"), Changes.Num(), *CoopData::Digest(Inputs.Manifest));
		return true;
	}
}
#endif

int32 UCoopBerlinDataCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	const bool bGenerate = FParse::Param(*Params, TEXT("Generate"));
	FString MapName;
	if (bGenerate == FParse::Param(*Params, TEXT("Check")) ||
		not FParse::Value(*Params, TEXT("Map="), MapName) || MapName != TEXT("Coop_Berlin"))
	{
		UE_LOG(LogTemp, Error, TEXT("Use -Map=Coop_Berlin with exactly one of -Generate or -Check"));
		return 1;
	}
	CoopBake::FInputs Inputs;
	if (CoopEncounter::VerifyCosts(Inputs.Error) && CoopBake::Inventory(Inputs) && CoopBake::Convert(Inputs)
		&& CoopBake::Publish(Inputs, bGenerate))
	{
		return 0;
	}
	UE_LOG(LogTemp, Error, TEXT("Berlin content refused %s"), *Inputs.Error);
#endif
	return 1;
}
