// Copyright (C) Bas Blokzijl - All rights reserved.

#include "WorldBuilderBrushSet.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderMapLibrary.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderSession.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderTextCut.h"

namespace WorldBuilderBrushSetsPrivate
{
	const TCHAR* const FileName = TEXT("BrushSets.txt");
	const TCHAR* const TestFileName = TEXT("BrushSetsTest.txt");
	// One set on a line: its name and then the ids of its members.
	const TCHAR* const Separator = TEXT("\t");
	constexpr int64 MaxFileBytes = 256 * 1024;
	constexpr int32 MaxIdLength = 128;

	/** @return A name that fits on a line of the file. */
	FString CleanName(const FString& Name)
	{
		FString Clean = Name;
		for (TCHAR& Letter : Clean)
		{
			Letter = FChar::IsControl(Letter) || FChar::IsLinebreak(Letter) ? TEXT(' ') : Letter;
		}
		return WorldBuilderTextCut::Left(Clean.TrimStartAndEnd(), WorldBuilderBrushSets::MaxNameLength).TrimEnd();
	}

	bool ReadLine(const FString& Line, FWorldBuilderBrushSet& OutSet)
	{
		TArray<FString> Parts;
		constexpr bool bLeavesOutEmpty = false;
		// Without its empty name, a line would take its first object for the name.
		Line.ParseIntoArray(Parts, Separator, bLeavesOutEmpty);
		OutSet.Name = Parts.IsEmpty() ? FString() : CleanName(Parts[0]);
		if (OutSet.Name.IsEmpty())
		{
			return false;
		}
		for (int32 Index = 1; Index < Parts.Num() && OutSet.Members.Num() < WorldBuilderBrushSets::MaxMembers; ++Index)
		{
			const FString Id = Parts[Index].TrimStartAndEnd();
			if (not Id.IsEmpty() && Id.Len() <= MaxIdLength)
			{
				OutSet.Members.AddUnique(FName(*Id));
			}
		}
		return not OutSet.Members.IsEmpty();
	}
}

TArray<FName> WorldBuilderBrushSets::GetUsable(const TArray<FName>& Members, const UWorldBuilderCatalog& Catalog,
                                               const FName LandscapeId)
{
	TArray<FName> Usable;
	TOptional<EWorldBuilderPalette> Palette;
	for (const FName Id : Members)
	{
		const FWorldBuilderCatalogEntry* const Entry = Catalog.FindEntry(Id);
		const bool bFits = Entry && Entry->bCanScatter
			&& (Entry->Landscapes.IsEmpty() || Entry->Landscapes.Contains(LandscapeId))
			&& Palette.Get(Entry->GetPalette()) == Entry->GetPalette();
		if (bFits && Usable.Num() < MaxMembers)
		{
			Palette = Entry->GetPalette();
			Usable.AddUnique(Id);
		}
	}
	return Usable;
}

// ------------------------------------------------------------------------------------------------------- The file

TArray<FWorldBuilderBrushSet> WorldBuilderBrushSets::Read(const FString& Text)
{
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	TArray<FWorldBuilderBrushSet> Sets;
	for (const FString& Line : Lines)
	{
		FWorldBuilderBrushSet Set;
		if (WorldBuilderBrushSetsPrivate::ReadLine(Line, Set))
		{
			// Leaves out what is too much, and keeps the last one of two with the same name.
			Keep(Set, Sets);
		}
	}
	return Sets;
}

FString WorldBuilderBrushSets::Write(const TArray<FWorldBuilderBrushSet>& Sets)
{
	using namespace WorldBuilderBrushSetsPrivate;
	FString Text;
	for (const FWorldBuilderBrushSet& Set : Sets)
	{
		Text += CleanName(Set.Name);
		for (const FName Id : Set.Members)
		{
			Text += Separator + Id.ToString();
		}
		Text += TEXT("\n");
	}
	return Text;
}

FString WorldBuilderBrushSets::GetFilePath()
{
	using namespace WorldBuilderBrushSetsPrivate;
	return WorldBuilderMapLibrary::GetFolder() / (UWorldBuilderSession::GetIsAutomaticTest() ? TestFileName : FileName);
}

TArray<FWorldBuilderBrushSet> WorldBuilderBrushSets::Load(const FString& FilePath)
{
	// A power cut can leave a file with nothing but zeros.
	WorldBuilderMapLibrary::RepairFile(FilePath, [](const TArray<uint8>& Bytes) { return not Bytes.IsEmpty() && Bytes[0] != 0; });
	const int64 Size = IFileManager::Get().FileSize(*FilePath);
	FString Text;
	const bool bIsRead = Size > 0 && Size <= WorldBuilderBrushSetsPrivate::MaxFileBytes
		&& FFileHelper::LoadFileToString(Text, *FilePath);
	return bIsRead ? Read(Text) : TArray<FWorldBuilderBrushSet>();
}

bool WorldBuilderBrushSets::Save(const FString& FilePath, const TArray<FWorldBuilderBrushSet>& Sets)
{
	const FString Text = Write(Sets);
	if (Text.IsEmpty())
	{
		return WorldBuilderMapLibrary::DeleteWithLeftovers(FilePath);
	}
	const FTCHARToUTF8 Letters(*Text);
	return WorldBuilderMapLibrary::WriteFile(
		FilePath, TArray<uint8>(reinterpret_cast<const uint8*>(Letters.Get()), Letters.Length()));
}

bool WorldBuilderBrushSets::Keep(const FWorldBuilderBrushSet& Set, TArray<FWorldBuilderBrushSet>& Sets)
{
	FWorldBuilderBrushSet Clean = Set;
	Clean.Name = WorldBuilderBrushSetsPrivate::CleanName(Set.Name);
	if (Clean.Name.IsEmpty() || Clean.Members.IsEmpty())
	{
		return false;
	}
	FWorldBuilderBrushSet* const Known = Sets.FindByPredicate([&Clean](const FWorldBuilderBrushSet& Other)
	{
		return Other.Name.Equals(Clean.Name, ESearchCase::IgnoreCase);
	});
	if (Known)
	{
		*Known = MoveTemp(Clean);
		return true;
	}
	if (Sets.Num() >= MaxSets)
	{
		return false;
	}
	Sets.Add(MoveTemp(Clean));
	return true;
}

// -------------------------------------------------------------------------------------------------------- Spacing

FWorldBuilderScatterSpacing::FWorldBuilderScatterSpacing(const double SpacingCm, const TMap<FName, double>& Members)
	: M_SpacingCm(SpacingCm), M_LargestCm(SpacingCm), M_Radii(Members)
{
	double Sum = 0.0;
	double Largest = 0.0;
	for (const TPair<FName, double>& Member : M_Radii)
	{
		Sum += Member.Value;
		Largest = FMath::Max(Largest, Member.Value);
	}
	M_MeanRadiusCm = M_Radii.IsEmpty() ? 0.0 : Sum / M_Radii.Num();
	constexpr double BothSides = 2.0;
	M_LargestCm = FMath::Max(SpacingCm, Largest * BothSides);
}

double FWorldBuilderScatterSpacing::Get(const FName NewMember, const FName OnMap) const
{
	const double* const First = M_Radii.Find(NewMember);
	const double* const Second = M_Radii.Find(OnMap);
	if (not First || not Second || M_MeanRadiusCm <= 0.0)
	{
		return M_SpacingCm;
	}
	constexpr double BothSides = 2.0;
	const double Share = (*First + *Second) / (BothSides * M_MeanRadiusCm);
	// Large things need no more room than it takes to stand beside each other, however thin the density is.
	return Share <= 1.0 ? M_SpacingCm * Share
		       : FMath::Min(M_SpacingCm * Share, FMath::Max(M_SpacingCm, *First + *Second));
}
