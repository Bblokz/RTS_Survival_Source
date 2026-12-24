#include "CoopEncounterData.h"

#include "JsonObjectConverter.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"

namespace CoopData
{
	FString Hash(const FString& Text)
	{
		const FTCHARToUTF8 Bytes(*Text);
		FRTSStartWire Buffer;
		Buffer.Data.Append(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length());
		return Buffer.Digest();
	}

	FString Digest(const FCoopBundle& Bundle)
	{
		// Only ordered arrays and reflected scalar fields. No UObject, FName, map or save metadata.
		FString Text;
		return FJsonObjectConverter::UStructToJsonObjectString(Bundle, Text, 0, 0, 0, nullptr, false)
			? Hash(Text) : FString();
	}

	FString Path(const FString& Name)
	{
		return FString(Generated) + Name + TEXT(".DA_CoopBerlin_") + Name;
	}

	static FString Identity(const FString& Source, const ERTSGameDifficulty Difficulty, const FCoopRoll Roll)
	{
		return FString::Printf(TEXT("%d/%d/%d/%d/"), static_cast<int32>(Difficulty),
			Roll.Seed, Roll.Occurrence, Roll.Wave) + Source;
	}

	static FCoopJob Missing(const FString& Source)
	{
		FCoopJob Job;
		Job.Error = TEXT("UnknownSourceOrGroup:") + Source;
		return Job;
	}
}

namespace CoopEncounterPrivate
{
	/**
	 * @brief The saved encounters were bought with the saved prices, so each of those must still be the price in code.
	 * @param Saved Prices the encounter data was made with.
	 * @return False when a price changed or its unit is gone. Units that were added since then do not matter.
	 */
	static bool GetAreSavedPricesCurrent(const TArray<FCoopPrice>& Saved)
	{
		const TArray<FCoopPrice> Known = CoopEncounter::Prices();
		for (const FCoopPrice& Price : Saved)
		{
			const FCoopPrice* const Current = Known.FindByPredicate([&Price](const FCoopPrice& Candidate)
			{
				return Candidate.Type.Equals(Price.Type, ESearchCase::CaseSensitive);
			});
			if (not Current || not FCoopPrice::StaticStruct()->CompareScriptStruct(&Price, Current, PPF_None))
			{
				return false;
			}
		}
		return not Saved.IsEmpty();
	}
}

const FCoopEncounterRow* FCoopEncounterProvider::Find(const FString& Source, const ERTSGameDifficulty Difficulty) const
{
	return M_Rows.FindByPredicate([&Source, Difficulty](const FCoopEncounterRow& Row)
	{
		return Row.Recipe.Difficulty == Difficulty && Row.Recipe.Source == Source;
	});
}

bool FCoopEncounterProvider::InstallFixture(const TArray<FCoopRecipe>& Recipes, FString& Error)
{
	*this = FCoopEncounterProvider();
	for (const FCoopRecipe& Recipe : Recipes)
	{
		if (Find(Recipe.Source, Recipe.Difficulty) || not CoopEncounter::Validate(Recipe, Error))
		{
			if (Error.IsEmpty())
			{
				Error = TEXT("DuplicateSource:") + Recipe.Source;
			}
			M_Rows.Reset();
			return false;
		}
		M_Rows.AddDefaulted_GetRef().Recipe = Recipe;
	}
	return not M_Rows.IsEmpty();
}

bool FCoopEncounterProvider::Install(const TArray<const UCoopEncounterData*>& Assets, FString& Error)
{
	*this = FCoopEncounterProvider();
	TArray<FString> Outputs;
	TArray<FCoopEncounterRow> Rows;
	TArray<FCoopRecipe> Sources;
	const UCoopEncounterData* Manifest = nullptr;
	bool bValues = false;
	for (const UCoopEncounterData* Asset : Assets)
	{
		if (not IsValid(Asset) || Asset->Seal.IsEmpty() || Asset->Seal != CoopData::Digest(Asset->Content)
			|| Asset->GetPathName() != CoopData::Path(Asset->Content.Name))
		{
			Error = TEXT("MissingOrEditedOutput:") + GetNameSafe(Asset);
			return false;
		}
		const FCoopBundle& Bundle = Asset->Content;
		if (Bundle.RandomVersion != CoopEncounter::StreamVersion || Bundle.RecipeSeed != CoopEncounter::GoldenSeed)
		{
			Error = TEXT("StreamVersion");
			return false;
		}
		if (Bundle.Name == TEXT("Manifest"))
		{
			if (Manifest)
			{
				Error = TEXT("DuplicateManifest");
				return false;
			}
			Manifest = Asset;
			continue;
		}
		bValues |= Bundle.Name == TEXT("Values") && CoopEncounterPrivate::GetAreSavedPricesCurrent(Bundle.Values);
		Outputs.Add(Bundle.Name + TEXT("=") + Asset->Seal);
		Rows.Append(Bundle.Rows);
	}
	Outputs.Sort();
	if (not Manifest || not bValues || Manifest->Content.Outputs != Outputs)
	{
		Error = TEXT("PartialManifest");
		return false;
	}
	for (const FCoopEncounterRow& Row : Rows)
	{
		Sources.Add(Row.Recipe);
	}
	if (not InstallFixture(Sources, Error))
	{
		return false;
	}
	M_Rows = MoveTemp(Rows);
	M_Digest = Manifest->Seal;
	M_Dependencies = Manifest->Content.Dependencies;
	return true;
}

int32 FCoopEncounterProvider::Value(const FString& Type) const
{
	return CoopEncounter::Value(Type);
}

FString FCoopEncounterProvider::Digest() const
{
	return M_Digest;
}

TArray<FString> FCoopEncounterProvider::Dependencies() const
{
	return M_Dependencies;
}

TArray<FCoopRecipe> FCoopEncounterProvider::Recipes() const
{
	TArray<FCoopRecipe> Result;
	for (const FCoopEncounterRow& Row : M_Rows)
	{
		Result.Add(Row.Recipe);
	}
	return Result;
}

FCoopJob FCoopEncounterProvider::Resolve(const FString& Source, const ERTSGameDifficulty Difficulty,
	const int32 Seed, const int32 Occurrence, const int32 Wave)
{
	const FCoopRoll Roll{Seed, Occurrence, Wave};
	const FCoopEncounterRow* Row = Find(Source, Difficulty);
	if (not Row || Wave <= 0 || Row->Recipe.Group == ECoopGroup::Muster)
	{
		return CoopData::Missing(Source);
	}
	if (Row->bFixed)
	{
		return Row->Golden;
	}
	const FString Key = CoopData::Identity(Source, Difficulty, Roll);
	if (const FCoopJob* Cached = M_Jobs.Find(Key))
	{
		return *Cached;
	}
	return M_Jobs.Add(Key, CoopEncounter::Resolve(Row->Recipe, Roll));
}

FCoopJob FCoopEncounterProvider::Gather(const FString& Source, const ERTSGameDifficulty Difficulty,
	const FCoopRoll Roll) const
{
	const FCoopEncounterRow* Row = Find(Source, Difficulty);
	return Row && Row->Recipe.Group == ECoopGroup::Muster
		? CoopEncounter::Originals(Row->Recipe, Roll) : CoopData::Missing(Source);
}

FCoopJob FCoopEncounterProvider::ReleaseMuster(const FString& Source, const ERTSGameDifficulty Difficulty,
	const FCoopRoll Roll, const TArray<FCoopPick>& Survivors)
{
	const FCoopEncounterRow* Row = Find(Source, Difficulty);
	if (not Row || Row->Recipe.Group != ECoopGroup::Muster)
	{
		return CoopData::Missing(Source);
	}
	const FString Key = CoopData::Identity(Source, Difficulty, Roll);
	if (const FCoopJob* Cached = M_Jobs.Find(Key))
	{
		return *Cached;
	}
	return M_Jobs.Add(Key, CoopEncounter::Muster(Row->Recipe, Survivors));
}
